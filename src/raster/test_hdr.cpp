#include "image.h"
#include <cmath>
#include <filesystem>
#include <fstream>
using namespace raster;
#define CHECK(x) do {if(!(x)) throw std::runtime_error(#x);} while(0)
static Bytes file(std::string size,Bytes data) {
    std::string head="#?RADIANCE\r\nEXPOSURE=2\r\nFORMAT=32-bit_rle_rgbe\r\n\r\n"+size+"\r\n";
    Bytes b(head.begin(),head.end());
    b.insert(b.end(),data.begin(),data.end());
    return b;
}
static void bad(const Bytes& b) {
    try {openHdr(b);} catch(const Failure&) {return;}
    throw std::runtime_error("accepted bad RGBE");
}
static void save(std::string path,const Bytes& b) {
    std::ofstream f(std::filesystem::u8path(path),std::ios::binary);
    CHECK(f.write((const char*)b.data(),b.size()));
}
int main() {
    auto p=decode(file("+X 2 +Y 2",{128,64,32,131,0,0,0,0,255,255,255,255,128,64,0,125}),".hdr");
    CHECK(!p.alpha && p.rgba.empty() && p.minimum==0 && p.maximum==std::ldexp(255.5f,119));
    CHECK(p.rgb(0,1)[0]==4.015625f && p.rgb(1,0)[1]==64.5f/2048);
    CHECK(p.rgb(0,0)[2]==0 && p.rgb(1,1)[0]==p.maximum);
    CHECK(openHdr(file("-X 2 -Y 1",{128,0,0,129,0,0,0,0})).rgb(1,0)[0]==128.5f/128);
    Bytes flat(64,128);
    CHECK(openHdr(file("-Y 2 +X 8",flat)).rgb(7,1)[2]==128.5f/256);
    flat[32]=flat[33]=2;flat[34]=0;flat[35]=8;bad(file("-Y 2 +X 8",flat));
    Bytes scan{2,2,0,8,136,128,8,64,65,66,67,68,69,70,71,136,32,136,131};
    Bytes rows;
    for(int i=0;i<8;++i) {
        rows.insert(rows.end(),scan.begin(),scan.end());
        rows.back()=131-i;
    }
    auto b=file("-Y 8 +X 8",rows);
    std::string path="光照 39.hdr";
    save(path,b);
    auto q=load(path,".hdr");
    CHECK(q.rgb(7,0)[1]==71.5f/32 && q.rgb(0,7)[0]==128.5f/4096);
    CHECK(q.minimum==32.5f/4096 && q.maximum==128.5f/32);
    for(size_t i=0;i<b.size();++i) bad(Bytes(b.begin(),b.begin()+i));
    auto corrupt=b;corrupt[b.size()-rows.size()+4]=137;bad(corrupt);save("broken.hdr",corrupt);
    for(unsigned i:{3,4,6,15}) {auto r=scan;r[i]=0;bad(file("-Y 1 +X 8",r));}
    b.push_back(0);bad(b);
    for(auto s:{"-Y 0 +X 1","-Y 8192 +X 8192","-X 2 +X 1","-Y 1 +X 1 extra","-Y 999999999999 +X 1"})
        bad(file(s,{}));
    bad(file("-Y 1 +X 1",{1,1,1,3}));
    auto xyze=file("-Y 1 +X 1",{128,0,0,128});
    xyze[xyze.size()-20]='?';bad(xyze);
}
