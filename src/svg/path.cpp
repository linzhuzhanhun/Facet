#include "internal.h"
namespace svg {
// SVG implementation notes, F.6 endpoint-to-center conversion.
// Use at most 45 degrees per cubic; pin the final endpoint to avoid drift.
void Path::arc(double rx,double ry,double angle,bool large,bool sweep,Point end) {
    require(rx>=0 && ry>=0);
    if(end.x==p.x && end.y==p.y) return;
    if(!rx || !ry) {push('L',end);return;}
    double a=std::fmod(angle,360)*pi/180,c=std::cos(a),s=std::sin(a);
    auto delta=(p-end)*.5;
    double u=(c*delta.x+s*delta.y)/rx,v=(-s*delta.x+c*delta.y)/ry;
    double len=std::hypot(u,v);
    require(len>1e-12 && len<=1e12,Issue::Limit);
    if(len>1) {rx*=len;ry*=len;u/=len;v/=len;len=1;}
    auto project=[&](Point q){return Point{c*rx*q.x-s*ry*q.y,s*rx*q.x+c*ry*q.y};};
    double k=(large==sweep?-1:1)*std::sqrt(std::max(0.,1-len*len))/len;
    Point offset{v*k,-u*k};
    auto center=(p+end)*.5+project(offset);
    double t=std::atan2(v-offset.y,u-offset.x);
    double dt=std::atan2(-v-offset.y,-u-offset.x)-t;
    if(sweep && dt<0) dt+=2*pi;
    if(!sweep && dt>0) dt-=2*pi;
    int count=std::max(1,int(std::ceil(std::abs(dt)/(pi/4))));
    dt/=count;
    double h=4./3*std::tan(dt/4);
    auto tangent=[&](double f){return project({-std::sin(f),std::cos(f)})*h;};
    for(int i=0;i<count;++i) {
        auto control=p+tangent(t);
        t+=dt;
        auto dest=i+1==count?end:center+project({std::cos(t),std::sin(t)});
        push('C',control,dest-tangent(t),dest);
    }
}
void Path::read(Text data) {
    Numbers n{data};
    char cmd=0,prev=0;
    Point last{};
    while(n.more()) {
        char ch=n.s.front();
        if((ch>='A'&&ch<='Z')||(ch>='a'&&ch<='z')) {
            cmd=ch;
            n.s.remove_prefix(1);
            n.after=false;
        }
        require(cmd!=0);
        bool rel=cmd>='a';
        char op=rel?cmd-32:cmd;
        require(prev || op=='M');
        auto pair=[&](){return Point{n.get(),n.get()}+(rel?p:Point{});};
        if(op=='Z') {push('Z');cmd=0;}
        else if(op=='M'||op=='L') {
            push(op,pair());
            if(op=='M') cmd=rel?'l':'L';
        } else if(op=='H') push('L',{n.get()+(rel?p.x:0),p.y});
        else if(op=='V') push('L',{p.x,n.get()+(rel?p.y:0)});
        else if(op=='C'||op=='S') {
            Point first=op=='C'?pair():(prev=='C'||prev=='S'?p*2-last:p);
            last=pair();
            push('C',first,last,pair());
        } else if(op=='Q'||op=='T') {
            last=op=='Q'?pair():(prev=='Q'||prev=='T'?p*2-last:p);
            Point dest=pair();
            push('C',p+(last-p)*(2./3),dest+(last-dest)*(2./3),dest);
        } else if(op=='A') {
            double rx=n.get(),ry=n.get(),rot=n.get();
            bool large=n.flag(),sweep=n.flag();
            arc(rx,ry,rot,large,sweep,pair());
        } else throw Error(Issue::Unsupported);
        prev=op;
    }
    require(prev!=0);
}
}
