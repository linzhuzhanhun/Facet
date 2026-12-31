#include "image.h"
#include "bc7_vectors.h"
#include "bc6_vectors.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
using namespace raster;
namespace {
#define REQUIRE(ok) do {if(!(ok)) throw std::runtime_error("DDS line "+std::to_string(__LINE__));} while(0)
void set(Bytes& b,int offset,uint32_t u) {
    for(int i=0;i<4;++i) b.at(offset+i)=uint8_t(u>>(8*i));
}
Bytes header(const char* tag,unsigned dxgi=0,unsigned w=4,unsigned h=4,unsigned count=1,unsigned block=16) {
    Bytes b(dxgi?148:128);
    set(b,0,0x20534444);set(b,4,124);
    set(b,8,0x1007|(count>1?0x20000:0)|(block?0x80000:8));
    set(b,12,h);set(b,16,w);set(b,20,block?((w+3)/4)*((h+3)/4)*block:w*4);
    set(b,28,count);set(b,76,32);set(b,80,4);
    set(b,108,count>1?0x401008:0x1000);
    for(int i=0;i<4;++i) b[84+i]=tag[i];
    if(dxgi) {set(b,128,dxgi);set(b,132,3);set(b,140,1);}
    return b;
}
void save(const char* name,const Bytes& b) {
    std::ofstream out(name,std::ios::binary);
    REQUIRE(out.write((const char*)b.data(),b.size()));
}
void reject(const Bytes& b) {
    try {decode(b,".dds");} catch(const Failure&) {return;}
    throw std::runtime_error("bad DDS accepted");
}
void color(Bytes& b,unsigned rgb565,unsigned second=0,unsigned indices=0) {
    size_t i=b.size();
    b.resize(i+8);
    set(b,int(i),rgb565|(second<<16));
    set(b,int(i)+4,indices);
}
void ramp(Bytes& b,uint8_t first,uint8_t second) {
    b.push_back(first);b.push_back(second);
    uint64_t selectors=0;
    for(int i=0;i<16;++i) selectors|=uint64_t(i%8)<<(i*3);
    for(int k=0;k<6;++k) b.push_back(uint8_t(selectors>>(k*8)));
}
bool close(double a,double b) {return std::abs(a-b)<1e-9;}
}
int main() {
    for(auto& block:blocks6) for(int sign=0;sign<2;++sign) {
        auto bytes=header("DX10",95+sign);
        bytes.insert(bytes.end(),block,block+16);
        auto f=openDds(bytes);
        REQUIRE(!f.alpha && !f.padding && !f.snorm && f.linear.size()==48 && f.rgba.empty());
        for(unsigned k=0;k<48;++k) {
            unsigned v=block[16+48*sign+k],e=(v>>10)&31,m=v&1023;
            float ref=std::ldexp(float(e?1024+m:m),e?int(e)-25:-24);
            REQUIRE(f.linear[k]==(v&32768?-ref:ref));
        }
    }
    {
        auto bytes=header("DX10",96,4,4,2);
        set(bytes,140,2);set(bytes,136,4);set(bytes,112,0xfe00);
        for(unsigned i=0;i<24;++i) {
            auto v=blocks6[(10+i)%14];
            bytes.insert(bytes.end(),v,v+16);
        }
        auto f=openDds(bytes);
        REQUIRE(f.rgb(0,0)[1]==-0.74267578125f && f.minimum<0);
        for(unsigned i=0;i<24;++i) {
            auto q=surface(f,i%2,i/12,(i/2)%6);
            REQUIRE(q.width==(i%2?2u:4u) && q.linear.size()==3*q.width*q.width);
            auto v=blocks6[(10+i)%14];
            auto single=header("DX10",96);single.insert(single.end(),v,v+16);
            REQUIRE(q.rgb(0,0)[0]==openDds(single).rgb(0,0)[0]);
        }
        save("cube6.dds",bytes);
        for(auto prefix:{19,23,27,31}) {auto z=bytes;z[z.size()-16]=prefix;reject(z);save("invalid6.dds",z);}
        auto z=bytes;set(z,144,1);reject(z);
        bytes.pop_back();reject(bytes);
    }
    auto chain=header("DXT1",0,8,4,4,8);
    color(chain,0xf800);color(chain,0x07e0);
    color(chain,0x001f);color(chain,0xffff);color(chain,0,0xffff,3);
    auto p=decode(chain,".dds");
    REQUIRE(p.width==8 && p.height==4 && p.alpha1 && p.levels==4);
    REQUIRE(p.at(0,0)[0]==255 && p.at(7,3)[1]==255);
    auto q=mip(p,1);
    REQUIRE(q.width==4 && q.height==2 && q.at(3,1)[2]==255);
    q=mip(q,2);REQUIRE(q.width==2 && q.height==1 && q.at(1,0)[0]==255);
    q=mip(q,3);REQUIRE(q.width==1 && q.height==1 && q.at(0,0)[3]==0);
    bool caught=false;
    try {mip(p,4);} catch(const Failure&) {caught=true;}
    REQUIRE(caught);
    save("levels.DDS",chain);
    for(size_t n=0;n<chain.size();++n) reject(Bytes(chain.begin(),chain.begin()+n));
    auto bad=chain;bad.pop_back();save("short.dds",bad);
    bad=chain;bad.push_back(0);reject(bad);
    for(auto field:{0,4,8,12,16,20,28,76,80,84,112}) {
        bad=chain;set(bad,field,0xffffffff);reject(bad);
    }
    auto bc1=header("DX10",72,4,4,1,8);
    color(bc1,0,65535,0xe4);
    auto one=decode(bc1,".dds");
    REQUIRE(one.layout=="UNORM sRGB" && one.at(2,0)[0]==127 && one.at(3,0)[3]==0);
    set(bc1,144,3);one=decode(bc1,".dds");
    REQUIRE(!one.alpha && one.at(3,0)[3]==255);
    for(int id:{70,95,97,100,0}) {bad=bc1;set(bad,128,id);reject(bad);}
    for(int field:{132,136,140,144}) {bad=bc1;set(bad,field,2);reject(bad);}
    auto two=header("DXT3");
    two.insert(two.end(),{0x10,0x32,0x54,0x76,0x98,0xba,0xdc,0xfe});
    color(two,0,65535,0xe4);
    auto d2=decode(two,".dds");
    REQUIRE(d2.at(2,0)[1]==85 && d2.at(3,0)[0]==170);
    for(int i=0;i<16;++i) REQUIRE(d2.rgba[i*4+3]==i*17);
    save("explicit.dds",two);
    auto three=header("DXT5");
    ramp(three,210,0);color(three,0xf800,0x001f,0xe4);
    auto d3=decode(three,".dds");
    REQUIRE(d3.at(2,0)[3]==180 && d3.at(3,3)[3]==30 && d3.at(2,0)[0]==170);
    save("alpha.dds",three);
    for(auto name:{"BC4U","ATI1","BC4S"}) {
        auto four=header(name,0,4,4,1,8);
        ramp(four,0,100);
        auto d=decode(four,".dds");
        REQUIRE(d.components==1 && !d.alpha && d.at(3,1)[0]==255 && d.at(3,1)[1]==0);
        REQUIRE(d.at(2,1)[0]==0 && close(sampleRG(d,2,0)[0],20./(d.snorm?127:255)));
        if(!d.snorm) save("red.dds",four);
    }
    for(unsigned id:{80,81,83,84}) {
        auto b=header("DX10",id,4,4,1,id<83?8:16);
        ramp(b,128,127);
        if(id>=83) ramp(b,127,129);
        auto d=decode(b,".dds");
        REQUIRE(!d.alpha && d.components==(id<83?1u:2u) && d.at(0,0)[2]==0);
        REQUIRE(d.snorm==(id==81 || id==84));
        if(d.snorm) {
            REQUIRE(d.at(0,0)[0]==0 && d.at(1,0)[0]==255);
            REQUIRE(close(sampleRG(d,2,0)[0],-.6));
            REQUIRE(sampleRG(d,2,3)[0]==-1 && sampleRG(d,3,3)[0]==1);
            if(id==84) {
                REQUIRE(close(sampleRG(d,2,0)[1],5./7));
                save("signed.dds",b);
            }
        } else REQUIRE(d.at(0,0)[0]==128 && d.at(1,0)[0]==127);
    }
    for(auto name:{"ATI2","BC5U","BC5S"}) {
        auto b=header(name,0,7,3,1,16);
        for(int j=0;j<2;++j) {ramp(b,10,100);ramp(b,20,80);}
        auto d=decode(b,".dds");
        REQUIRE(d.width==7 && d.height==3 && d.rgba.size()==84 && d.components==2);
        REQUIRE(close(sampleRG(d,6,2)[1],32./(d.snorm?127:255)));
    }
    for(unsigned id:{28,29,87,88,91,93}) {
        auto b=header("DX10",id,3,2,2,0);
        for(int i=0;i<7;++i) b.insert(b.end(),{10,20,30,40});
        auto d=decode(b,".dds");
        REQUIRE(d.at(2,1)[0]==(id<30?10:30) && d.at(0,0)[3]==40);
        REQUIRE(d.padding==(id==88 || id==93) && d.alpha!=d.padding);
        REQUIRE(mip(d,1).width==1);
        if(id==91) save("bgra.dds",b);
    }
    auto raw=header("    ",0,1,1,1,0);
    set(raw,80,65);set(raw,84,0);set(raw,88,32);
    set(raw,92,255);set(raw,96,0xff00);set(raw,100,0xff0000);set(raw,104,0xff000000);
    raw.insert(raw.end(),{10,20,30,40});
    REQUIRE(decode(raw,".dds").at(0,0)[0]==10);
    set(raw,100,255);set(raw,92,0xff0000);
    REQUIRE(decode(raw,".dds").at(0,0)[0]==30);
    set(raw,28,2);set(raw,8,0x2100f);raw.insert(raw.end(),4,0);reject(raw);
    // Surface and codec regression vectors.
    // Direct3D slice order: +X,-X,+Y,-Y,+Z,-Z, each with its complete mip chain.
    for(bool legacy:{true,false}) {
        auto b=legacy?header("    ",0,4,4,3,0):header("DX10",28,4,4,3,0);
        set(b,112,0xfe00);
        if(legacy) {
            set(b,80,65);set(b,84,0);set(b,88,32);
            set(b,92,255);set(b,96,0xff00);set(b,100,0xff0000);set(b,104,0xff000000);
        } else {set(b,136,4);set(b,140,2);}
        unsigned layers=legacy?1:2;
        for(unsigned layer=0;layer<layers;++layer) for(unsigned face=0;face<6;++face)
            for(int size:{4,2,1}) for(int y=0;y<size;++y) for(int x=0;x<size;++x)
                b.insert(b.end(),{uint8_t(100*layer+10*face),uint8_t(size*40+x),uint8_t(y*50),255});
        auto cube=decode(b,".dds");
        REQUIRE(cube.layers==layers && cube.faces==6 && cube.levels==3);
        for(unsigned layer=0;layer<layers;++layer) for(unsigned face=0;face<6;++face)
            for(unsigned lv=0;lv<3;++lv) {
                auto im=surface(cube,lv,layer,face);
                REQUIRE(im.width==(4u>>lv) && im.width==im.height);
                for(unsigned y=0;y<im.height;++y) for(unsigned x=0;x<im.width;++x) {
                    auto t=im.at(x,y);
                    REQUIRE(t[0]==layer*100+face*10 && t[1]==40*im.width+x && t[2]==50*y);
                }
                REQUIRE(mip(im,0).at(0,0)[0]==layer*100+face*10);
            }
        save(legacy?"legacy.dds":"cubes.dds",b);
        auto broken=b;set(broken,112,0x7e00);reject(broken);
        broken=b;set(broken,12,2);reject(broken);
        broken=b;broken.pop_back();reject(broken);
        if(!legacy) {
            save("partial.dds",broken);
            broken=b;set(broken,136,0);reject(broken);
            broken=b;set(broken,112,0);REQUIRE(decode(broken,".dds").faces==6);
            for(unsigned count:{0u,1u,342u,0xffffffffu}) {
                broken=b;set(broken,140,count);reject(broken);
            }
        }
        bool failed=false;
        try {surface(cube,0,0,6);} catch(const Failure&) {failed=true;}
        REQUIRE(failed);
    }
    auto array=header("DX10",84,4,4,2,16);
    set(array,140,3);
    for(int i=0;i<6;++i) {ramp(array,10*i,127);ramp(array,127-10*i,0);}
    auto tex=decode(array,".dds");
    REQUIRE(tex.faces==1 && tex.layers==3);
    auto last=surface(tex,1,2,0);
    REQUIRE(close(sampleRG(last,0,0)[0],50./127) && close(sampleRG(last,0,0)[1],77./127));
    save("layers.dds",array);
    auto seven=header("DX10",99,4,4,1,16);
    set(seven,108,0x1008);set(seven,140,8);
    for(auto& v:vectors7) seven.insert(seven.end(),v,v+16);
    auto bc7=decode(seven,".dds");
    for(int i=0;i<8;++i) {
        auto im=surface(bc7,0,i,0);
        REQUIRE(im.alpha==(i>=4) && im.layout=="UNORM sRGB");
        REQUIRE(std::equal(im.rgba.begin(),im.rgba.end(),vectors7[i]+16));
    }
    save("modes.dds",seven);
    seven[148+7*16]=0;reject(seven);
    auto tail=header("DX10",98,2,2,2,16);
    for(int i:{6,0}) tail.insert(tail.end(),vectors7[i],vectors7[i]+16);
    auto tiny=decode(tail,".dds");
    REQUIRE(tiny.alpha && tiny.rgba.size()==16 && tiny.at(1,1)[2]==vectors7[6][38]);
    REQUIRE(!mip(tiny,1).alpha && mip(tiny,1).at(0,0)[0]==vectors7[0][16]);
    save("tiny7.dds",tail);
    std::cout<<"DDS formats, signed ramps, block edges, mips and malformed headers OK\n";
}
