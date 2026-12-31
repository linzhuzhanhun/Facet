#include "seams.h"
#include <iostream>
#include <limits>
using namespace raster;
#define CHECK(v) do{if(!(v)) throw std::runtime_error(#v);}while(0)
static Seams run(const Picture& p,int mode=0) {
    Seams s;
    do {s.step(p,mode);} while(!s.ready(p));
    return s;
}
int main() {
    auto p=load("grid.TGA",".tga");
    auto s=run(p);
    auto x=s.axis[0].edge,y=s.axis[1].edge;
    CHECK(x.finite==6 && x.peak==230 && x.channel==0 && x.line==0);
    CHECK(x.sum==230+200+10+220+120+210);
    CHECK(y.peak==230 && y.line==1 && y.channel==0);
    CHECK(s.axis[0].depth==1 && s.axis[1].band.sum==y.sum);
    s.step(p,4);
    CHECK(s.axis[0].edge.sum==191 && s.axis[1].edge.sum==319);
    CHECK(run(p,5).axis[0].edge.finite==8);
    auto gray=load("gray-alpha.tga",".tga");
    CHECK(run(gray,2).axis[0].edge.finite==1 && run(gray,5).axis[0].edge.finite==2);
    auto signedRG=load("signed.dds",".dds");
    s=run(signedRG);
    CHECK(s.axis[0].depth==2 && s.axis[0].band.finite==16 && s.axis[1].edge.finite==8);
    CHECK(s.axis[0].edge.peak<=2 && s.axis[0].edge.peak>0);
    auto hdr=load("光照 39.hdr",".hdr");
    s=run(hdr);
    CHECK(s.axis[0].edge.peak==7./32 && s.axis[1].edge.peak>3 && s.axis[1].depth==4);
    Picture t;t.width=1;t.height=4;
    t.linear={0,1,NAN, 1,2,3, 1,2,3, -1,INFINITY,4};
    s=run(t);
    CHECK(!s.axis[0].depth && s.axis[1].edge.finite==1 && s.axis[1].edge.invalid==2);
    CHECK(s.axis[1].band.finite==4 && s.axis[1].band.mean()==.25);
    auto cube=load("cube6.dds",".dds");
    CHECK(run(cube).axis[0].edge.finite==12 && run(surface(cube,1,1,4)).axis[0].edge.finite==6);
    p.width=8192;p.height=8;p.rgba.resize(4*p.width*p.height,0);
    p.rgba[4*8192*3+4*8191]=255;
    using Clock=std::chrono::steady_clock;
    auto start=Clock::now();s=run(p,5);
    CHECK(s.axis[0].edge.peak==255 && s.axis[0].edge.line==3 && s.axis[1].band.finite==131072);
    auto end=Clock::now();
    for(int i=0;i<1000;++i) s.step(p,5);
    CHECK(s.axis[1].band.finite==131072);
    std::cout<<sizeof(s)<<" bytes, 8192 x 8 in "<<std::chrono::duration<double,std::milli>(end-start).count()<<" ms\n";
}
