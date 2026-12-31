#include "path.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>
#include <string_view>

namespace gcode {
namespace {
// Decimal words only. E starts a new word even without whitespace.
struct Words {
    std::string_view rest;
    void trim() {
        while (!rest.empty() && (rest.front()==' ' || rest.front()=='\t' || rest.front()=='\r'))
            rest.remove_prefix(1);
    }
    bool next(char& letter,double& n) {
        letter=rest.front();
        if (letter>='a' && letter<='z') letter-=32;
        rest.remove_prefix(1);
        trim();
        if (!rest.empty() && rest.front()=='+') {
            rest.remove_prefix(1);
            if (!rest.empty() && rest.front()=='-') return false;
        }
        // Integer words dominate typical G0/G1 streams.
        size_t digits=0;
        unsigned value=0;
        while (digits<rest.size() && digits<9 && rest[digits]>='0' && rest[digits]<='9')
            value=value*10+unsigned(rest[digits++]-'0');
        if (digits && (digits==rest.size() ||
            (rest[digits]!='.' && (rest[digits]<'0' || rest[digits]>'9')))) {
            n=value;
            rest.remove_prefix(digits);
            trim();
            return true;
        }
        auto r=std::from_chars(rest.data(),rest.data()+rest.size(),n,std::chars_format::fixed);
        if (r.ec!=std::errc{} || !std::isfinite(n) || std::abs(n)>1e9) return false;
        rest.remove_prefix(r.ptr-rest.data());
        trim();
        return true;
    }
};
struct State {
    Point pos,offset;
    double e=0,unit=1;
    bool relative=false, relativeE=false;

    bool xy=true, incrementalCenter=true;
    int afterDeposit=0;

    void append(Path& out,Point end,bool deposit,bool continuation=false,bool helical=false) {
        if (out.moves.size()>=1000000) throw std::length_error("moves");
        (deposit?out.extrusion:out.travel).add(int(out.moves.size()),pos,end);
        out.moves.push_back({end});
        if (deposit) {
            ++out.deposits;
            bool flat=!helical && std::abs(end.z-pos.z)<=.0001;
            if (continuation) out.layers.back().z=end.z;
            else if (out.layers.empty() || helical || std::abs(end.z-out.layers.back().z)>.0001)
                out.layers.push_back({end.z,afterDeposit,flat});
            else if (!flat) out.layers.back().planar=false;
            afterDeposit=int(out.moves.size());
        }
        pos=end;
    }

    // XY arcs use relative I/J even when the endpoint is absolute.
    // Split at quadrant extrema so the preview bounds include each apex.
    bool arc(Path& out,Point end,double i,double j,double radius,bool clockwise,bool deposit) {
        constexpr double pi=3.141592653589793;
        if (radius!=0) {
            double dx=end.x-pos.x,dy=end.y-pos.y,chord=std::hypot(dx,dy);
            double r=std::abs(radius);
            if (chord<1e-8 || chord>2*r+1e-9) return false;
            double h=std::sqrt(std::max(0.,r*r-chord*chord/4));
            double k=((radius<0)!=clockwise?-h:h)/chord;
            i=dx/2-dy*k;
            j=dy/2+dx*k;
        }
        double x=pos.x+i,y=pos.y+j,r=std::hypot(i,j);
        if (r<1e-6 ||
            std::abs(std::hypot(end.x-x,end.y-y)-r)>std::min(.01,r*.001) ||
            std::max(std::abs(x),std::abs(y))+r>1e6) return false;
        double sign=clockwise?-1:1;
        double start=sign*std::atan2(-j,-i);
        double stop=sign*std::atan2(end.y-y,end.x-x);
        if (end.x==pos.x && end.y==pos.y) stop=start+2*pi;
        else if (stop<=start) stop+=2*pi;
        const double initial=start,z=pos.z;
        bool continuation=false;
        double step=std::min(pi/36,2*std::acos(1-std::min(.02/r,1.0)));
        while (start<stop) {
            double next=std::min(stop,(std::floor(start/(pi/2)+1e-12)+1)*(pi/2));
            int count=std::max(1,int(std::ceil((next-start)/step)));
            for (int k=1;k<=count;++k) {
                double angle=sign*(start+(next-start)*k/count);
                append(out,k==count && next==stop?end:
                    Point{x+r*std::cos(angle),y+r*std::sin(angle),
                          z+(end.z-z)*(sign*angle-initial)/(stop-initial)},
                    deposit,continuation,end.z!=z);
                continuation=true;
            }
            start=next;
        }
        return true;
    }

    void line(Words w,int number,Path& out) {
        w.trim();
        if (w.rest.empty()) return;
        auto issue=[&](Reason why){
            if (out.issues.size()<4096) out.issues.push_back({number,why,int(out.moves.size())});
            bool bad=why==Reason::Syntax || why==Reason::Duplicate || why==Reason::Limit || why==Reason::Arc;
            ++(bad?out.malformed:out.unsupported);
        };
        char c;
        double code;
        if (!w.next(c,code)) return issue(Reason::Syntax);
        if (c=='M' && (code==82 || code==83)) {
            if (!w.rest.empty()) return issue(Reason::Syntax);
            relativeE=code==83;
            return;
        }
        if (c!='G') return issue(Reason::Command);
        if (code==20 || code==21) {
            if (!w.rest.empty()) return issue(Reason::Syntax);
            unit=code==20?25.4:1;
            return;
        }
        if (code==17 || code==18 || code==19 || code==90.1 || code==91.1) {
            if (!w.rest.empty()) return issue(Reason::Syntax);
            if (code<20) xy=code==17;
            else incrementalCenter=code==91.1;
            if (!xy || !incrementalCenter) return issue(Reason::Plane);
            return;
        }
        if (code==90 || code==91) {
            if (!w.rest.empty()) return issue(Reason::Syntax);
            relative=relativeE=code==91;
            return;
        }
        bool circle=code==2 || code==3;
        if (!circle && code!=0 && code!=1 && code!=92) return issue(Reason::Command);
        double v[8]{};
        bool has[8]{};
        while (!w.rest.empty()) {
            double n;
            if (!w.next(c,n)) return issue(Reason::Syntax);
            auto i=std::string_view("XYZEFIJR").find(c);
            if (i>=8 || (!circle && i>=5)) return issue(Reason::Parameter);
            if (has[i]) return issue(Reason::Duplicate);
            has[i]=true;
            v[i]=n*unit;
        }
        if (has[4] && v[4]<=0) return issue(Reason::Syntax);
        if (!circle && !(has[0]||has[1]||has[2]||has[3]||has[4])) return issue(Reason::Syntax);
        if (code==92) {
            if (has[4] || !(has[0]||has[1]||has[2]||has[3])) return issue(Reason::Syntax);
            if (has[0]) offset.x=pos.x-v[0];
            if (has[1]) offset.y=pos.y-v[1];
            if (has[2]) offset.z=pos.z-v[2];
            if (has[3]) e=v[3];
            return;
        }
        auto axis=[&](int i,double p,double origin){return has[i]?(relative?p:origin)+v[i]:p;};
        Point end{axis(0,pos.x,offset.x),axis(1,pos.y,offset.y),axis(2,pos.z,offset.z)};
        double de=has[3]?v[3]-(relativeE?0:e):0;
        if (std::max({std::abs(end.x),std::abs(end.y),std::abs(end.z)})>1e6) return issue(Reason::Limit);
        if (circle) {
            if (!xy || !incrementalCenter) return issue(Reason::Plane);
            if ((has[7] && (has[5] || has[6] || !v[7])) ||
                !arc(out,end,v[5],v[6],v[7],code==2,de>0)) return issue(Reason::Arc);
        } else if (end.x!=pos.x || end.y!=pos.y || end.z!=pos.z) {
            append(out,end,de>0);
        }
        e+=de;
    }
};
}
Path parse(std::istream& in) {
    Path out;
    State state;
    char line[4098];
    int number=0;
    size_t bytes=0;
    while (in.getline(line,sizeof line)) {
        bytes+=in.gcount();
        if (bytes>128*1024*1024) throw std::length_error("bytes");
        auto size=in.gcount()-(in.eof()?0:1);
        std::string_view s(line,size);
        if (++number==1 && s.substr(0,3)=="\xef\xbb\xbf") s.remove_prefix(3);
        state.line({s.substr(0,s.find(';'))},number,out);
    }
    if (!in.eof() || in.bad() || out.moves.empty()) throw std::runtime_error("invalid path");
    Box full;
    for (auto index:{&out.extrusion,&out.travel})
        for (auto& b:index->bounds) {
            full.include(b.low);
            full.include(b.high);
        }
    out.low=full.low;
    out.high=full.high;
    return out;
}
}
