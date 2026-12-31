#include "image.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include "dfd_vectors.h"
#include "bc7_vectors.h"
#include "bc6_vectors.h"
#ifdef FACET_KTX_ZSTD
#include <zstd.h>
#endif
using namespace raster;
namespace {
#define EXPECT(ok) do {if(!(ok)) throw std::runtime_error("KTX2 line "+std::to_string(__LINE__));} while(0)
void put(Bytes& b,size_t at,uint32_t value) {
    for(int i=0;i<4;++i) b.at(at+i)=uint8_t(value>>(8*i));
}
void append(Bytes& b,uint32_t value) {
    b.resize(b.size()+4);put(b,b.size()-4,value);
}
void align(Bytes& b,size_t n) {while(b.size()%n) b.push_back(0);}
void save(const char* file,const Bytes& b) {
    std::ofstream f(file,std::ios::binary);EXPECT(f.write((const char*)b.data(),b.size()));
}
void reject(const Bytes& b) {
    try {decode(b,".ktx2");} catch(const Failure&) {return;}
    throw std::runtime_error("invalid KTX2 accepted");
}
Bytes make(unsigned vk,unsigned w,unsigned h,unsigned layers,unsigned faces,std::vector<Bytes> levels,
           std::string orientation="",bool zstd=false) {
    Bytes b{0xab,'K','T','X',' ','2','0',0xbb,13,10,26,10};
    b.resize(80+24*levels.size());
    put(b,12,vk);put(b,16,1);put(b,20,w);put(b,24,h);put(b,32,layers);put(b,36,faces);
    put(b,40,unsigned(levels.size()));put(b,44,zstd?2:0);
    auto& words=descriptors.at(vk);
    put(b,48,unsigned(b.size()));put(b,52,words[0]);
    for(auto n:words) append(b,n);
    if(!orientation.empty()) {
        auto pos=b.size();
        std::string kv=std::string("KTXorientation")+'\0'+orientation+'\0';
        append(b,unsigned(kv.size()));b.insert(b.end(),kv.begin(),kv.end());align(b,4);
        put(b,56,unsigned(pos));put(b,60,unsigned(b.size()-pos));
    }
    for(size_t j=levels.size();j>0;--j) {
        size_t at=80+24*(j-1);
        auto& payload=levels[j-1];
        put(b,at+16,unsigned(payload.size()));
#ifdef FACET_KTX_ZSTD
        if(zstd) {
            Bytes packed(ZSTD_compressBound(payload.size()));
            size_t n=ZSTD_compress(packed.data(),packed.size(),payload.data(),payload.size(),3);
            EXPECT(!ZSTD_isError(n));packed.resize(n);payload.swap(packed);
        }
#endif
        if(!zstd) align(b,std::max(4u,words[5]));
        put(b,at,unsigned(b.size()));put(b,at+8,unsigned(payload.size()));
        b.insert(b.end(),payload.begin(),payload.end());
    }
    return b;
}
}
int main() {
    {
        Bytes block(blocks6[10],blocks6[10]+16),pair=block;
        pair.insert(pair.end(),16,0);
        auto b=make(143,5,3,0,1,{pair,block},"lu");
        auto f=openKtx(b);
        EXPECT(!f.alpha && f.linear.size()==45 && f.rgb(4,2)[1]==457.5f && f.rgb(0,2)[1]==0);
        EXPECT(mip(f,1).rgb(1,0)[1]==457.5f);
        save("edge6.ktx2",b);
        auto z=b;z[128+28+3]^=64;reject(z);
        z=b;z[z.size()-48]=19;reject(z);
        b.pop_back();reject(b);
        auto a=make(144,4,4,2,1,{pair});
        auto p=openKtx(a);
        EXPECT(p.rgb(0,0)[1]==-0.74267578125f && surface(p,0,1,0).maximum==0);
#ifdef FACET_KTX_ZSTD
        auto compressed6=make(144,4,4,2,1,{pair},"",true);
        EXPECT(openKtx(compressed6).linear==p.linear);
        save("signed6.ktx2",compressed6);
#endif
    }
    for(auto& entry:descriptors) {
        unsigned vk=entry.first;
        Bytes payload(entry.second[5],0);
        if(vk>=145) std::copy_n(vectors7[6],16,payload.begin());
        if(vk>=131 && vk<=134) payload[4]=3;
        if(vk<100) for(unsigned j=0;j<payload.size();++j) payload[j]=uint8_t(12+j);
        auto b=make(vk,1,1,0,1,{payload});
        auto p=decode(b,".ktx2");
        EXPECT(p.width==1 && p.height==1 && p.bytes==b.size() && p.levels==1);
        EXPECT(p.snorm==(vk==10 || vk==17 || vk==140 || vk==142));
        EXPECT((p.layout.find("sRGB")!=std::string::npos)==((entry.second[3]>>16)==2));
        if(vk==131 || vk==132) EXPECT(!p.alpha && !p.padding && p.rgba[3]==255);
        if(vk==133 || vk==134) EXPECT(p.alpha1 && p.rgba[3]==0);
        if(vk>=145) EXPECT(p.rgba[3]==88 && p.rgba[0]==24);
        if(vk==44 || vk==50) EXPECT(p.rgba==Bytes({14,13,12,15}));
        if(vk>130) {put(b,40,0);reject(b);}
        else {put(b,40,0);EXPECT(decode(b,".ktx2").levels==1);}
    }
    Bytes rgba{10,20,30,0, 40,50,60,255, 70,80,90,128, 100,110,120,255};
    for(std::string dir:{"rd","ru","ld","lu"}) {
        auto b=make(43,2,2,0,1,{rgba},dir);
        auto p=decode(b,".ktx2");
        int first=(dir[0]=='l'?1:0)+(dir[1]=='u'?2:0);
        EXPECT(p.at(0,0)[0]==10+30*first && p.at(1,1)[0]==100-30*first);
        if(dir=="lu") save("oriented.ktx2",b);
    }
    auto rg=make(17,2,1,0,1,{{0,20,128,127}},"ld");
    auto sign=decode(rg,".ktx2");
    EXPECT(sampleRG(sign,0,0)[0]==-1 && sampleRG(sign,0,0)[1]==1);
    EXPECT(sign.rgba==Bytes({0,255,0,255,128,148,0,255}));
    save("snorm.ktx2",rg);
    Bytes red{255,0,0x01,0,0,0,0,0}; // selector 1 at source top left
    auto bc=make(139,3,2,0,1,{red},"lu");
    auto crop=decode(bc,".ktx2");
    EXPECT(crop.at(2,1)[0]==0 && sampleRG(crop,2,1)[0]==0 && sampleRG(crop,0,0)[0]==1);
    auto packed=make(9,3,2,0,1,{{1,2,3,4,5,6},{99}});
    auto small=decode(packed,".ktx2");
    EXPECT(small.at(2,1)[0]==6 && mip(small,1).at(0,0)[0]==99);
    packed[packed.size()-7]=2;reject(packed);
    std::vector<Bytes> levels;
    for(int side:{4,2,1}) {
        Bytes bytes;
        for(int layer=0;layer<2;++layer) for(int face=0;face<6;++face)
            for(int y=0;y<side;++y) for(int x=0;x<side;++x)
                bytes.insert(bytes.end(),{uint8_t(layer*100+face*10),uint8_t(side*40+x),uint8_t(50*y),255});
        levels.push_back(bytes);
    }
    auto file=make(37,4,4,2,6,levels,"rd");
    save("cubes.ktx2",file);
    auto test=[&](const Bytes& b) {
        auto p=decode(b,".ktx2");
        EXPECT(p.levels==3 && p.layers==2 && p.faces==6 && p.bytes==b.size());
        for(unsigned i=0;i<3;++i) for(unsigned layer=0;layer<2;++layer) for(unsigned face=0;face<6;++face) {
            auto q=surface(p,i,layer,face);
            EXPECT(q.width==(4u>>i));
            EXPECT(std::equal(q.rgba.begin(),q.rgba.end(),levels[i].begin()+(layer*6+face)*q.rgba.size()));
        }
    };
    test(file);
#ifdef FACET_KTX_ZSTD
    auto z=make(37,4,4,2,6,levels,"rd",true);
    test(z);save("zstd.ktx2",z);
    auto damaged=z;damaged.back()^=0xff;damaged[z[128]|(z[129]<<8)]=0;reject(damaged);
    damaged=z;damaged[96]=1;reject(damaged);
    damaged=z;damaged.push_back(0);++damaged[88];reject(damaged);
#else
    auto z=file;put(z,44,2);reject(z);
#endif
    for(unsigned i:{0,12,16,20,24,28,32,36,40,44,48,52,56,60,64,72,80,84,88,92,96,100,104,
                    128,152,156,160,164,168,172,176,180,184,188,192,244,248}) {
        auto bad=file;put(bad,i,0xffffffffu);reject(bad);
    }
    auto bad=file;put(bad,80,268);reject(bad);save("alias.ktx2",bad);
    bad=file;bad[248]='J';reject(bad);
    bad=file;bad[264]='u';reject(bad);
    bad=file;bad[265]=1;reject(bad);
    bad=file;put(bad,12,43);reject(bad);
    bad=file;put(bad,12,0);reject(bad);
    bad=file;put(bad,12,157);reject(bad);
    bad=file;put(bad,44,1);reject(bad);
    bad=file;bad.push_back(0);reject(bad);
    for(size_t i=0;i<file.size();++i) reject(Bytes(file.begin(),file.begin()+i));
    reject(make(145,1,1,0,1,{Bytes(16)}));
    std::cout<<"KTX2 descriptors, levels, cubes, directions and rejection OK\n";
}
