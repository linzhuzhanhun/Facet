#include "histogram.h"
#include <iostream>
#include <limits>
using namespace raster;
#define CHECK(x) do {if(!(x)) throw std::runtime_error(#x);} while(0)
using H=Histogram;
static H inspect(const Picture& p,bool bench=false) {
    H h;h.init(p);
    using Clock=std::chrono::steady_clock;
    auto start=Clock::now();
    double worst=0;unsigned ticks=0;
    while(h.busy()) {
        auto t=Clock::now();h.step(p);
        worst=std::max(worst,std::chrono::duration<double,std::milli>(Clock::now()-t).count());
        ++ticks;
    }
    if(bench) std::cout<<p.width<<" x "<<p.height<<" in "<<ticks<<" steps, max "<<worst
        <<" ms, total "<<std::chrono::duration<double,std::milli>(Clock::now()-start).count()<<" ms\n";
    for(int c=0;c<4;++c) if(h.available(p,c)) {
        auto& s=h.channels[c];
        CHECK(s.finite+s.nan+s.plus+s.minus==h.total);
        unsigned sum=0;
        for(auto n:s.bins) sum+=n;
        CHECK(sum+s.above+(h.lo==0?s.negative:0)==s.finite);
    }
    return h;
}
int main(int argc,char**) {
    auto p=load("grid.TGA",".tga");
    auto h=inspect(p);
    CHECK(h.channels[0].mean()==127.5 && h.channels[0].bins[240]==2);
    CHECK(h.channels[3].left==1 && h.channels[3].right==1);
    for(auto i:{0u,3u,0u}) {h.locate(H::High);h.step(p);CHECK(h.hit==i);}
    h.clear();CHECK(h.hit==H::none && !h.busy());
    auto s=load("signed.dds",".dds");
    h=inspect(s);
    CHECK(h.lo==-1 && h.hi==1 && !h.available(s,2) && !h.available(s,3));
    CHECK(h.channels[0].negative==8 && h.channels[0].left==4 && h.channels[0].right==4);
    CHECK(h.channels[1].bins[219]==2);
    auto a=load("光照 39.hdr",".hdr");
    h=inspect(a);CHECK(h.channels[0].above==24 && h.channels[0].max==4.015625);
    CHECK(!h.available(a,3));
    auto cube=load("cube6.dds",".dds");h=inspect(cube);
    CHECK(h.total==16 && h.channels[1].negative>0);
    auto next=surface(cube,1,1,2);
    h.init(next);CHECK(h.done==0 && h.hit==H::none && h.total==4);
    h.step(next);CHECK(h.channels[1].finite==4);
    Picture f;f.width=7;f.height=1;f.components=1;f.exr=true;
    for(float x:{NAN,INFINITY,-INFINITY,-2.f,0.f,1.f,3.f}) f.linear.insert(f.linear.end(),3,x);
    h=inspect(f);auto& c=h.channels[0];
    CHECK(h.gray && !h.available(f,1) && c.mean()==.5 && c.negative==1 && c.above==1);
    CHECK(c.nan==1 && c.plus==1 && c.minus==1 && c.left==1 && c.right==1);
    for(auto i:{0u,1u,2u,0u}) {h.locate(H::Special);h.step(f);CHECK(h.hit==i);}
    auto gray=load("gray-alpha.tga",".tga");
    h=inspect(gray);CHECK(h.gray && !h.available(gray,1) && h.available(gray,3));
    CHECK(h.channels[0].mean()==7 && h.channels[3].mean()==65);
    {
        H q;q.init(p,Region::drag(1,1,1,0));q.step(p);
        CHECK(q.total==2 && q.channels[0].mean()==125 && q.partial==1 && q.channels[3].right==1);
        q.locate(H::High);CHECK(q.index(p,q.hit)==3);
        CHECK(q.values(p,q.hit)[0]==240 && q.hidden==0);
        q.init(p,{0,0,1,1});q.step(p);CHECK(q.hidden==1 && q.channels[3].left==1);
        q.init(p);q.step(p);CHECK(q.partial==2 && q.hidden==1);
        CHECK(Region::pixel(5,5,2,4)==0 && Region::pixel(9,5,2,4)==2);
        CHECK(Region::pixel(-100,5,.25f,4)==0 && Region::pixel(100,-20,.25f,4)==3);
        bool refused=false;
        try {q.init(p,{1,0,2,1});} catch(const Failure&) {refused=true;}
        CHECK(refused);
        q.init(s,{2,0,1,1});q.step(s);
        CHECK(!q.available(s,3) && std::abs(q.channels[0].min+.6)<1e-7);
        Picture ex;ex.width=5;ex.height=1;ex.alpha=true;
        ex.linear={0,1,0,0, 1,1,1,.5f, 0,0,0,1, 0,0,0,-1, 0,0,0,NAN};
        q.init(ex);q.step(ex);
        CHECK(q.partial==1 && q.hidden==1 && q.channels[3].left==1 && q.channels[3].right==1);
        q.init(ex,{1,0,4,1});q.step(ex);q.selected=3;q.locate(H::Special);
        CHECK(q.index(ex,q.hit)==4 && q.hidden==0);
    }
    if(argc>1) {
        p.width=p.height=4096;p.rgba.resize(4*p.width*p.height,100);
        p.rgba.back()=255;
        auto large=inspect(p,true);CHECK(large.channels[3].right==2);
        std::cout<<"cache bytes "<<sizeof(H)<<"\n";
    }
}
