#include "read.h"
#include <charconv>
#include <map>
#include <string_view>

namespace plots {
namespace {
using S=std::string_view;
using dxf::Point;
constexpr double pi=3.141592653589793;
bool take(S& s,S prefix){
    if(s.substr(0,prefix.size())!=prefix)return false;
    s.remove_prefix(prefix.size());return true;
}
struct Tool {int index;double w,h;char shape;};
struct Reader {
    dxf::Drawing d;
    int line=1,commands=0,whole=0,frac=0,mode=1;
    char zeros=0;
    bool done=false,multi=false,started=false,header=false,absolute=false,decimal=false;
    double unit=0,declared=0;
    Point pos{};
    bool haveX=false,haveY=false;
    std::map<int,Tool> tools;
    Tool* tool=nullptr;
    void check(bool ok)const{if(!ok)throw dxf::Failure(line,"plot");}
    void unsupported()const{throw dxf::Failure(line,"unsupported");}
    int integer(S s){
        int n=0;auto end=s.data()+s.size();
        check(!s.empty()&&s.size()<=9&&s.front()>='0'&&s.front()<='9');
        auto r=std::from_chars(s.data(),end,n);
        check(r.ec==std::errc{}&&r.ptr==end);return n;
    }
    double number(S s){
        check(!s.empty()&&s.size()<=18&&s.find_first_not_of("0123456789.")==S::npos);
        double x=0;auto end=s.data()+s.size();auto r=std::from_chars(s.data(),end,x);
        check(r.ec==std::errc{}&&r.ptr==end&&x<=1e12);return x;
    }
    void format(S w,S f,char z){
        check(!whole&&!decimal);
        whole=integer(w);frac=integer(f);zeros=z;
        check(whole>=1&&whole<=6&&frac>=1&&frac<=6);
    }
    double coord(S& s,bool drill){
        bool neg=take(s,"-");if(!neg)take(s,"+");
        auto field=s.substr(0,s.find_first_not_of("0123456789."));
        s.remove_prefix(field.size());
        double v=number(field);
        if(field.find('.')!=S::npos)check(drill&&!whole);
        else{
            int missing=whole+frac-int(field.size());
            check(whole&&missing>=0&&(zeros||!missing));
            v*=std::pow(10.,(zeros=='T'?missing:0)-frac);
        }
        check(unit&&v*unit<=100000);
        return (neg?-v:v)*unit;
    }
    void define(int id,char shape,double w,double h,bool drill){
        check(unit&&id>=(drill?1:10)&&id<=9999&&!tools.count(id)&&tools.size()<256);
        w*=unit;h*=unit;check(w>0&&h>0&&w<=1000&&h<=1000);
        int i=int(tools.size());
        tools[id]={i,w,h,shape};
        std::string label=(drill?"T":"D")+std::to_string(id)+" "+shape+" "+std::to_string(w);
        if(shape=='R')label+=" x "+std::to_string(h);
        d.layers.push_back({label,drill?0x62e0fa:0xffbd5a});
        d.groups.emplace_back();d.groups.back().layers={i};
    }
    void select(int id){auto it=tools.find(id);check(it!=tools.end());tool=&it->second;}
    void segment(Point a,Point b,double width=0){
        check(++d.segments<=300000);
        auto& g=d.groups[tool->index];
        g.lines.push_back({a,b,d.layers[tool->index].rgb,width});g.box.add(a);g.box.add(b);
    }
    void flash(Point p){
        auto& g=d.groups[tool->index];g.snaps.push_back(p);
        double x=tool->w/2,y=tool->h/2;
        if(tool->shape=='R'){
            Point a=p+Point{x,y};
            for(int i=0;i<4;i++){
                if(i%2)y=-y;else x=-x;
                Point b=p+Point{x,y};segment(a,b);g.snaps.push_back(b);a=b;
            }
        }else{
            Point a=p+Point{x,0};
            for(int i=1;i<=64;i++){
                Point b=p+Point{x*cos(pi*i/32),x*sin(pi*i/32)};segment(a,b);a=b;
            }
        }
    }
    void move(S s,bool drill){
        Point p=pos,offset{};
        bool x=take(s,"X");if(x)p.x=coord(s,drill);
        bool y=take(s,"Y");if(y)p.y=coord(s,drill);
        bool i=take(s,"I");if(i)offset.x=coord(s,false);
        bool j=take(s,"J");if(j)offset.y=coord(s,false);
        int op=3;
        if(drill){if(!s.empty())unsupported();}
        else{if(!take(s,"D"))unsupported();op=integer(s);}
        check((x||haveX)&&(y||haveY)&&(x||y||(!drill&&(i||j))));
        if(op!=1||mode==1)check(!i&&!j);
        if(op!=2)check(tool);
        if(op==3)flash(p);
        else if(op==1){
            check(haveX&&haveY);
            if(tool->shape!='C')unsupported();
            auto& snaps=d.groups[tool->index].snaps;
            snaps.push_back(pos);snaps.push_back(p);
            if(mode==1){check(distance(pos,p)>0);segment(pos,p,tool->w);}
            else{
                if(!multi)unsupported();
                Point c=pos+offset;
                double r=distance(pos,c);
                check(r>0&&std::abs(distance(p,c)-r)<=std::min(.005,r*.001));
                double a=atan2(pos.y-c.y,pos.x-c.x);
                double span=atan2(p.y-c.y,p.x-c.x)-a;
                if(mode==2&&span>=0)span-=2*pi;
                if(mode==3&&span<=0)span+=2*pi;
                int n=int(ceil(std::abs(span)*std::max(32.,sqrt(r/.04))));
                check(n>=1&&n<=8192);
                snaps.push_back(c);
                Point last=pos;
                for(int k=1;k<=n;k++){
                    double t=a+span*k/n;
                    Point next=k==n?p:c+Point{r*cos(t),r*sin(t)};
                    segment(last,next,tool->w);last=next;
                }
            }
        }else check(op==2);
        pos=p;haveX=haveY=true;
    }
    void gerber(S s,bool extended){
        if(extended){
            if(take(s,"FS")){
                check(s.size()==8&&(s[0]=='L'||s[0]=='T')&&s.substr(1,2)=="AX"&&s[5]=='Y'&&s.substr(3,2)==s.substr(6));
                format(s.substr(3,1),s.substr(4,1),s[0]);
            }else if(s=="MOMM"||s=="MOIN"){check(!unit);unit=s=="MOMM"?1:25.4;}
            else if(take(s,"ADD")){
                auto k=s.find_first_not_of("0123456789");
                check(k!=S::npos&&k+2<s.size()&&s[k+1]==',');
                int id=integer(s.substr(0,k));char shape=s[k];s.remove_prefix(k+2);
                if(shape=='C'&&s.find('X')==S::npos){double w=number(s);define(id,shape,w,w,false);}
                else if(shape=='R'&&s.find('X')!=S::npos){
                    auto sep=s.find('X');define(id,shape,number(s.substr(0,sep)),number(s.substr(sep+1)),false);
                }else unsupported();
            }else if(take(s,"TF.FilePolarity,")){if(s!="Positive")unsupported();}
            else if(s!="LPD"&&!take(s,"TF.")&&!take(s,"TA.")&&!take(s,"TO.")&&!take(s,"TD"))unsupported();
            return;
        }
        if(s=="M02"){done=true;return;}
        if(take(s,"G04")){if(s.find("TF.FilePolarity,Negative")!=S::npos)unsupported();return;}
        if(s=="G75"){multi=true;return;}
        if(take(s,"G01"))mode=1;
        else if(take(s,"G02"))mode=2;
        else if(take(s,"G03"))mode=3;
        else if(take(s,"D")){select(integer(s));return;}
        if(!s.empty()){
            if(s.front()!='X'&&s.front()!='Y'&&s.front()!='I'&&s.front()!='J')unsupported();
            check(whole&&unit);move(s,false);
        }
    }
    void excellon(S s){
        if(!started){check(s=="M48");started=header=true;return;}
        if(take(s,"; FORMAT={")){
            check(header&&s.size()>4&&s[1]==':'&&s[3]=='/'&&s.back()=='}');
            check(!unit&&!declared);
            S info=s.substr(3);
            if(take(info,"/ absolute / metric / "))declared=1;
            else if(take(info,"/ absolute / inch / "))declared=25.4;
            else unsupported();
            if(s.substr(0,3)=="-:-"){check(!whole&&info=="decimal}");decimal=true;}
            else{
                check(info=="suppress leading zeros}"||info=="suppress trailing zeros}"||info=="keep zeros}");
                format(s.substr(0,1),s.substr(2,1),info=="suppress leading zeros}"?'L':
                    info=="suppress trailing zeros}"?'T':0);
            }
            return;
        }
        if(take(s,";"))return;
        if(header){
            if(s=="FMAT,2")return;
            if(s=="%"){check(unit);header=false;return;}
            if(take(s,"T")){
                auto k=s.find('C');check(k!=S::npos);
                double w=number(s.substr(k+1));define(integer(s.substr(0,k)),'C',w,w,true);return;
            }
            if(!unit){
                if(take(s,"METRIC"))unit=1;
                else if(take(s,"INCH"))unit=25.4;
                else unsupported();
                if(!s.empty()&&s!=",TZ"&&s!=",LZ")unsupported();
                check(!declared||declared==unit);
                if(whole)check(zeros=='L'?s==",TZ":zeros=='T'?s==",LZ":s.empty());
                return;
            }
            unsupported();
        }
        if(s=="M30"){done=true;return;}
        if(s=="G90"){absolute=true;return;}
        if(s=="G05")return;
        if(take(s,"T")){select(integer(s));return;}
        if(!absolute||s.empty()||(s.front()!='X'&&s.front()!='Y'))unsupported();
        move(s,true);
    }
    dxf::Drawing parse(S s,bool drill){
        d.units=4;
        while(!s.empty()){
            if(s.front()=='\n'){line++;s.remove_prefix(1);continue;}
            if(s.front()=='\r'||s.front()==' '||s.front()=='\t'){s.remove_prefix(1);continue;}
            check(++commands<=300000&&!done);
            bool ext=!drill&&take(s,"%");
            auto k=s.find(drill?'\n':'*');
            if(drill&&k==S::npos)k=s.size();
            check(k>0&&k<=4096);
            S cmd=s.substr(0,k);s.remove_prefix(k+!drill);
            if(ext)check(take(s,"%"));
            if(drill){
                if(cmd.back()=='\r')cmd.remove_suffix(1);
                if(!cmd.empty())excellon(cmd);
            }else gerber(cmd,ext);
        }
        check(done&&d.segments);return std::move(d);
    }
};
}
dxf::Drawing read(std::istream& in,bool drill){
    std::string data;char buf[8192];
    while(in.read(buf,sizeof buf)||in.gcount()){
        if(data.size()+in.gcount()>16u*1024*1024)throw dxf::Failure(0,"limit");
        data.append(buf,in.gcount());
    }
    if(!in.eof()||in.bad()||data.find('\0')!=std::string::npos)throw dxf::Failure(0,"plot");
    return Reader{}.parse(data,drill);
}
}
