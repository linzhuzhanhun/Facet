#include "seams.h"
#include <zlib.h>
#include <fstream>
#include <filesystem>
#include <iostream>
using namespace raster;
#define CHECK(x) do{if(!(x))throw std::runtime_error("png line "+std::to_string(__LINE__));}while(0)
namespace {
void big(Bytes& b,unsigned n) {
    for(int i=3;i>=0;--i) b.push_back(uint8_t(n>>(8*i)));
}
void chunk(Bytes& b,const char* tag,const Bytes& data) {
    big(b,unsigned(data.size()));
    auto pos=b.size();
    b.insert(b.end(),tag,tag+4);
    b.insert(b.end(),data.begin(),data.end());
    big(b,crc32(0,b.data()+pos,unsigned(4+data.size())));
}
unsigned value(unsigned x,unsigned y,unsigned c) {
    if(!y && x<2) {
        unsigned first[]={32768+x,1,65535,x};
        return first[c];
    }
    if(c==3 && !y && x==2) return 65535;
    return (x*513+y*2049+257*c)&65535;
}
// Build the seven passes directly, independently of libpng.
Bytes png(unsigned type,unsigned depth,bool adam,bool key=false,bool broken=false,unsigned w=9,unsigned h=9) {
    Bytes b{137,80,78,71,13,10,26,10},header,raw;
    big(header,w);big(header,h);
    header.insert(header.end(),{uint8_t(depth),uint8_t(type),0,0,uint8_t(adam)});
    chunk(b,"IHDR",header);chunk(b,"gAMA",{0,0,177,143});
    if(key) chunk(b,"tRNS",{128,0});
    unsigned pass[][4]={{0,0,8,8},{4,0,8,8},{0,4,4,8},{2,0,4,4},{0,2,2,4},{1,0,2,2},{0,1,1,2},{0,0,1,1}};
    if(w<=9 && h<=9) for(unsigned i=adam?0:7;i<(adam?7u:8u);++i) {
        auto [x0,y0,dx,dy]=pass[i];
        if(x0>=w) continue;
        for(unsigned y=y0;y<h;y+=dy) {
            raw.push_back(0);
            for(unsigned x=x0;x<w;x+=dx) for(unsigned c=0;c<4;++c) {
                if(c==3?!(type&4):c && !(type&2)) continue;
                unsigned v=value(x,y,c);
                raw.push_back(uint8_t(v>>8));
                if(depth==16) raw.push_back(uint8_t(v));
            }
        }
    }
    uLongf n=compressBound(raw.size());
    Bytes packed(n);
    CHECK(compress(packed.data(),&n,raw.data(),raw.size())==Z_OK);
    packed.resize(n);if(broken) packed[0]=0;
    chunk(b,"IDAT",packed);chunk(b,"IEND",{});
    return b;
}
void reject(const Bytes& b,Issue why=Issue::Bad) {
    try {decode(b,".png");} catch(const Failure& f) {CHECK(f.reason==why);return;}
    throw std::runtime_error("unexpected PNG acceptance");
}
void save(const char* name,const Bytes& b) {
    std::ofstream f(std::filesystem::u8path(name),std::ios::binary);
    CHECK(f.write(reinterpret_cast<const char*>(b.data()),b.size()));
}
}
int main() {
    for(unsigned type:{0,2,4,6}) for(bool adam:{false,true}) for(unsigned depth:{8,16}) {
        auto p=decode(png(type,depth,adam),".png");
        CHECK(p.alpha==bool(type&4) && p.bits==depth*((type&2?3:1)+(type&4?1:0)));
        CHECK(p.rgba16.empty()==(depth==8));
        for(unsigned y=0;y<9;++y) for(unsigned x=0;x<9;++x) for(unsigned c=0;c<4;++c) {
            auto v=c==3 && !p.alpha?65535u:value(x,y,c==3 || (type&2)?c:0);
            if(depth==16) CHECK(p.raw16(x,y)[c]==v);
            CHECK(p.at(x,y)[c]==(depth==16?(v+128)/257:v>>8));
        }
    }
    auto key=decode(png(0,16,true,true),".png");
    CHECK(key.alpha && key.raw16(0,0)[3]==0 && key.raw16(1,0)[3]==65535);
    auto tiny=decode(png(4,16,true,false,false,1,1),".png");
    CHECK(tiny.raw16(0,0)[0]==32768 && tiny.raw16(0,0)[3]==0);
    auto b=png(6,16,true);
    save("深度 45.png",b);save("gray16.png",png(0,16,false));
    auto p=load("深度 45.png",".png");
    Histogram h;h.init(p,{0,0,3,1});h.step(p);
    CHECK(h.hi==65535 && h.hidden==1 && h.partial==1 && h.channels[3].right==1);
    CHECK(h.channels[0].bins[128]==2 && h.channels[0].max==32769);
    CHECK(h.channels[0].mean()==(32768+32769+1026)/3.);
    CHECK(h.channels[3].mean()==65536./3 && h.channels[2].bins[255]==2);
    Seams seams;seams.step(p,1);CHECK(seams.axis[0].edge.peak==32768-8*513);
    auto broken=png(6,16,true,false,true);reject(broken);save("broken16.png",broken);
    reject(png(2,16,false,false,false,8192,1025),Issue::PngLimit);
    reject(png(3,16,false));
    auto invalid=b;invalid[41]^=1;reject(invalid);
    for(size_t i=0;i<b.size();++i) reject(Bytes(b.begin(),b.begin()+i));
    std::cout<<"PNG 8/16 all channels, Adam7, tRNS, statistics, edges and invalid files passed\n";
}
