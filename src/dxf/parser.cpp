#include "drawing.h"
#include <charconv>
#include <map>
#include <string_view>

namespace dxf {
namespace {
constexpr double pi=3.141592653589793;
std::string key(std::string s) {
    for (auto& c:s) if (c>='a' && c<='z') c-=32;
    return s;
}
template<class T> T number(std::string_view s,int line) {
    if (!s.empty() && s.front()=='+') {
        s.remove_prefix(1);
        if (s.empty() || s.front()=='-') throw Failure(line,"number");
    }
    T n{};
    auto end=s.data()+s.size();
    auto r=std::from_chars(s.data(),end,n);
    if (r.ec!=std::errc{} || r.ptr!=end || !std::isfinite(n) || std::abs(double(n))>1e12)
        throw Failure(line,"number");
    return n;
}
struct Field {int code; std::string value;};
struct Record {
    std::string name;
    int line;
    std::vector<Field> fields;
    const std::string* get(int code) const {
        for (auto& f:fields) if (f.code==code) return &f.value;
        return nullptr;
    }
    std::string str(int code,std::string fallback="") const {
        auto s=get(code);
        return s?*s:fallback;
    }
    template<class T> T val(int code,T fallback) const {
        auto s=get(code);
        return s?number<T>(*s,line):fallback;
    }
    double req(int code) const {
        if (!get(code)) throw Failure(line,"missing");
        return val(code,0.);
    }
    Point point(int code=10) const {return {req(code),req(code+10)};}
};
struct Transform {
    Point x{1,0},y{0,1},offset{};
    Point vector(Point p) const {return x*p.x+y*p.y;}
    Point apply(Point p) const {return vector(p)+offset;}
};
struct Block {Point base; size_t begin,end; bool external;};
struct Vertex {Point p; double bulge;};
struct Parser {
    Drawing d;
    std::vector<Record> records;
    std::map<std::string,Block> blocks;
    std::map<std::string,int> names;
    std::map<std::vector<int>,size_t> groupIds;
    size_t work=0;
    void read(std::istream& in) {
        int line=0;
        size_t bytes=0;
        char buf[8194];
        auto part=[&](){
            ++line;
            std::string s(buf,size_t(in.gcount()-(in.eof()?0:1)));
            if (s.find('\0')!=s.npos) throw Failure(line,"binary");
            if (line==1 && s.substr(0,3)=="\xef\xbb\xbf") s.erase(0,3);
            bytes+=in.gcount();
            if (bytes>64*1024*1024 || line>3000000) throw Failure(line,"limit");
            auto start=s.find_first_not_of(" \t\r");
            return start==s.npos?std::string():s.substr(start,s.find_last_not_of(" \t\r")-start+1);
        };
        while (in.getline(buf,sizeof buf)) {
            auto token=part();
            if (token.empty()) continue;
            if (token.find("AutoCAD Binary")==0) throw Failure(line,"binary");
            int code=number<int>(token,line);
            if (code<0 || code>1071 || !in.getline(buf,sizeof buf)) throw Failure(line,"pair");
            auto value=part();
            if (code==999) continue;
            if (!code) {
                if (records.size()>=300000 || value.empty() || value.size()>128) throw Failure(line,"record");
                records.push_back({key(value),line-1,{}});
            } else {
                if (records.empty() || records.back().fields.size()>=100000) throw Failure(line,"fields");
                records.back().fields.push_back({code,std::move(value)});
            }
        }
        if (!in.eof() || in.bad() || records.empty() || records.back().name!="EOF" ||
            !records.back().fields.empty()) throw Failure(line,"EOF");
    }
    int layer(std::string name) {
        if (name.empty() || name.size()>255) throw Failure(0,"layer");
        auto id=names.emplace(key(name),int(d.layers.size()));
        if (id.second) {
            if (d.layers.size()>=1024) throw Failure(0,"limit");
            d.layers.push_back({name});
        }
        return id.first->second;
    }
    int rgb(const Record& r,int byLayer,int byBlock) {
        int t=r.val(420,-1);
        if (t>=0 && t<=0xffffff) return t;
        int n=r.val(62,256);
        if (n< -256 || n>256 || t!= -1) throw Failure(r.line,"color");
        n=std::abs(n);
        if (n==256) return byLayer;
        if (!n) return byBlock;
        constexpr int basic[]={0,0xff0000,0xffff00,0x00ff00,0x00ffff,0x0000ff,0xff00ff,0xffffff,0x808080,0xc0c0c0};
        if (n<10) return basic[n];
        d.approximate=true;
        if (n>=250) return (50+(n-250)*41)*0x010101;
        double h=(n/10-1)*.25;
        int v[]={255,165,127,76,38};
        auto channel=[&](int shift){
            double a=std::clamp(std::abs(std::fmod(h+shift,6.)-3)-1,0.,1.);
            return int(v[n%10/2]*(n%2?.5+.5*a:a));
        };
        return channel(0)*65536+channel(4)*256+channel(2);
    }
    void warn(const Record& r,std::string what) {
        ++d.skipped;
        if (d.warnings.size()<128) d.warnings.push_back(std::to_string(r.line)+"  "+r.name+" "+what);
    }
    void index(size_t& begin,size_t& end) {
        for (size_t i=0;i+1<records.size();) {
            auto& section=records[i++];
            if (section.name!="SECTION" || section.fields.empty() || section.fields.front().code!=2)
                throw Failure(section.line,"section");
            auto name=key(section.fields.front().value);
            size_t first=i;
            while (i<records.size() && records[i].name!="ENDSEC") {
                if (records[i].name=="SECTION" || records[i].name=="EOF") throw Failure(records[i].line,"section");
                ++i;
            }
            if (i==records.size()) throw Failure(section.line,"ENDSEC");
            if (name=="HEADER") {
                auto& f=section.fields;
                for (size_t k=1;k<f.size();++k) if (f[k].code==9 && f[k].value=="$INSUNITS") {
                    if (++k==f.size() || f[k].code!=70) throw Failure(section.line,"units");
                    d.units=number<int>(f[k].value,section.line);
                }
            } else if (name=="TABLES") {
                for (size_t k=first;k<i;++k) {
                    auto& r=records[k];
                    if (r.name!="LAYER") continue;
                    auto& l=d.layers[layer(r.str(2))];
                    if (key(r.str(6,"CONTINUOUS"))!="CONTINUOUS") d.simplified=true;
                    l.rgb=rgb(r,0xffffff,0xffffff);
                    l.visible=r.val(62,7)>0 && !(r.val(70,0)&1);
                }
            } else if (name=="ENTITIES") {
                if (begin) throw Failure(section.line,"duplicate");
                begin=first; end=i;
            } else if (name=="BLOCKS") {
                for (size_t k=first;k<i;++k) {
                    auto& r=records[k];
                    if (r.name!="BLOCK") throw Failure(r.line,"BLOCK");
                    size_t start=k+1;
                    while (++k<i && records[k].name!="ENDBLK") {}
                    auto id=key(r.str(2));
                    if (k==i || id.empty() || id.size()>255 || blocks.size()>=4096 ||
                        !blocks.emplace(id,Block{r.point(),start,k,bool((r.val(70,0)&(4|8|16)) || r.val(30,0.))}).second)
                        throw Failure(r.line,"block");
                }
            }
            ++i;
        }
    }
    void segment(Group& g,Point a,Point b,int color) {
        for (auto p:{a,b}) if (!(std::abs(p.x)<=1e12 && std::abs(p.y)<=1e12)) throw Failure(0,"range");
        if (++d.segments>1000000) throw Failure(0,"limit");
        g.box.add(a); g.box.add(b);
        g.lines.push_back({a,b,color});
    }
    // Sample transformed curves at most 3 degrees apart, including the
    // extrema of both output coordinates under the full affine transform.
    void arc(Group& g,const Transform& m,Point c,double radius,double start,double sweep,int color) {
        if (!(radius>0 && radius<=1e12) || !sweep) throw Failure(0,"radius");
        auto at=[&](double a){return m.apply(c+Point{std::cos(a),std::sin(a)}*radius);};
        double stop=start+sweep;
        if (sweep<0) std::swap(start,stop);
        std::vector<double> cuts{start,stop};
        for (double a:{std::atan2(m.y.x,m.x.x),std::atan2(m.y.y,m.x.y)}) {
            a+=std::ceil((start-a)/pi)*pi;
            for (;a<stop;a+=pi) if (a>start) cuts.push_back(a);
        }
        std::sort(cuts.begin(),cuts.end());
        auto prev=at(start);
        for (size_t i=1;i<cuts.size();++i) {
            double a=cuts[i-1],delta=cuts[i]-a;
            int steps=int(std::ceil(delta*60/pi));
            for (int j=1;j<=steps;++j) {
                auto next=at(a+delta*j/steps);
                segment(g,prev,next,color);
                prev=next;
            }
        }
        g.snaps.push_back(m.apply(c));
        if (std::abs(sweep)<2*pi) {
            g.snaps.push_back(at(start)); g.snaps.push_back(at(stop));
        }
    }
    static bool flat(const Record& r) {
        return !r.val(210,0.) && !r.val(220,0.) && r.val(230,1.)==1 &&
               !r.val(30,0.) && !r.val(31,0.) && !r.val(38,0.) && !r.val(39,0.);
    }
    void charge(const Record& r) {
        if ((work+=r.fields.size()+1)>5000000) throw Failure(r.line,"limit");
    }
    std::vector<Vertex> poly(const Record& r,size_t& i,size_t end,bool& supported) {
        std::vector<Vertex> v;
        if (r.val(70,0)&~129) supported=false;
        if (r.name=="POLYLINE") {
            if (r.val(40,0.) || r.val(41,0.)) supported=false;
            while (++i<end && records[i].name=="VERTEX") {
                auto& p=records[i];
                charge(p);
                if (p.val(70,0) || !flat(p) || p.val(40,0.) || p.val(41,0.)) supported=false;
                if (supported) v.push_back({p.point(),p.val(42,0.)});
            }
            if (i==end || records[i].name!="SEQEND") throw Failure(r.line,"SEQEND");
        } else {
            bool needY=false;
            for (auto& f:r.fields) {
                if (f.code==10) {
                    if (needY) throw Failure(r.line,"vertex");
                    v.push_back({{number<double>(f.value,r.line),0},0});
                    needY=true;
                } else if (f.code==20) {
                    if (!needY) throw Failure(r.line,"vertex");
                    v.back().p.y=number<double>(f.value,r.line);
                    needY=false;
                } else if (f.code==42) {
                    if (v.empty()) throw Failure(r.line,"bulge");
                    v.back().bulge=number<double>(f.value,r.line);
                } else if ((f.code==40 || f.code==41 || f.code==43) && number<double>(f.value,r.line))
                    supported=false;
            }
            if (needY || r.val(90,-1)!=int(v.size())) throw Failure(r.line,"count");
        }
        if (supported && v.size()<2) throw Failure(r.line,"polyline");
        return v;
    }
    void expand(size_t begin,size_t end,Transform m,std::vector<int> parents,int blockColor) {
        for (size_t i=begin;i<end;++i) {
            auto& r=records[i];
            charge(r);
            bool ok=flat(r);
            bool path=r.name=="POLYLINE" || r.name=="LWPOLYLINE";
            std::vector<Vertex> vertices;
            if (path) vertices=poly(r,i,end,ok);
            if (r.val(67,0) || (r.get(410) && key(r.str(410))!="MODEL")) {++d.paper;continue;}
            if (r.val(60,0)==1 || r.val(62,256)<0) {warn(r,"hidden");continue;}
            if (!ok) {warn(r,"3D/width/fit");continue;}
            auto style=key(r.str(6,"BYLAYER"));
            if ((style!="BYLAYER" && style!="BYBLOCK" && style!="CONTINUOUS") || r.get(440))
                d.simplified=true;
            auto name=r.str(8,"0");
            int id=name=="0" && !parents.empty()?parents.back():layer(name);
            int color=rgb(r,d.layers[id].rgb,blockColor);
            auto gates=parents;
            gates.push_back(id);
            if (r.name=="INSERT") {
                auto b=blocks.find(key(r.str(2)));
                if (b==blocks.end() || b->second.external || r.val(70,1)!=1 || r.val(71,1)!=1) {
                    warn(r,"xref/array/missing"); continue;
                }
                if (++d.instances>10000 || gates.size()>12) throw Failure(r.line,"limit");
                double a=std::fmod(r.val(50,0.),360.)*pi/180,sx=r.val(41,1.),sy=r.val(42,1.);
                if (!sx || !sy) throw Failure(r.line,"scale");
                Point x{std::cos(a),std::sin(a)};
                Transform t{m.vector(x*sx),m.vector(Point{-x.y,x.x}*sy),m.apply(r.point())};
                t.offset=t.offset-t.vector(b->second.base);
                expand(b->second.begin,b->second.end,t,gates,color);
                continue;
            }
            bool text=r.name=="MTEXT" || (r.name=="TEXT" && !r.val(72,0) && !r.val(73,0));
            if (!text && !path && r.name!="LINE" && r.name!="CIRCLE" && r.name!="ARC") {
                warn(r,""); continue;
            }
            auto entry=groupIds.emplace(gates,d.groups.size());
            if (entry.second) {
                if (d.groups.size()>=20000) throw Failure(r.line,"limit");
                d.groups.push_back({gates,{},{},{},{}});
            }
            auto& g=d.groups[entry.first->second];
            if (text) {
                Point anchor=m.apply(r.point());
                if (!(std::abs(anchor.x)<=1e12 && std::abs(anchor.y)<=1e12) || ++d.placeholders>10000)
                    throw Failure(r.line,"limit");
                g.text.push_back(anchor);
                warn(r,"[T]");
            } else if (r.name=="LINE") {
                auto a=m.apply(r.point()),b=m.apply(r.point(11));
                segment(g,a,b,color);
                g.snaps.push_back(a); g.snaps.push_back(b);
            } else if (!path) {
                double start=0,sweep=360;
                if (r.name=="ARC") {
                    double angle=r.req(50);
                    start=std::fmod(angle,360.);
                    sweep=std::fmod(r.req(51)-angle,360.);
                    if (!sweep && r.req(51)!=angle) sweep=360;
                    if (sweep<0) sweep+=360;
                }
                arc(g,m,r.point(),r.req(40),start*pi/180,sweep*pi/180,color);
            } else {
                size_t count=vertices.size();
                for (auto& v:vertices) g.snaps.push_back(m.apply(v.p));
                size_t edges=count-1+(r.val(70,0)&1);
                for (size_t j=0;j<edges;++j) {
                    auto a=vertices[j].p,b=vertices[(j+1)%count].p;
                    double bulge=vertices[j].bulge;
                    if (!bulge) segment(g,m.apply(a),m.apply(b),color);
                    else {
                        if (std::abs(bulge)<1e-9 || std::abs(bulge)>1e9) throw Failure(r.line,"bulge");
                        auto delta=b-a;
                        auto center=(a+b)*.5+Point{-delta.y,delta.x}*((1/bulge-bulge)*.25);
                        arc(g,m,center,distance(a,center),std::atan2(a.y-center.y,a.x-center.x),4*std::atan(bulge),color);
                    }
                }
            }
        }
    }
};
}
Drawing parse(std::istream& in) {
    Parser p;
    p.read(in);
    size_t first=0,end=0;
    p.index(first,end);
    p.expand(first,end,{}, {},0xffffff);
    if (!p.d.segments) throw Failure(0,"empty");
    return std::move(p.d);
}
}
