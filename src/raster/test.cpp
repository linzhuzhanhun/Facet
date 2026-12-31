#include "image.h"
#include "fixtures.h"
#include <fstream>
#include <iostream>
using namespace raster;
void require(bool v) {if(!v) throw std::runtime_error("raster assertion");}
void reject(Bytes b,const std::string& ext) {
    try {decode(std::move(b),ext);} catch(const Failure&) {return;}
    throw std::runtime_error("accepted invalid "+ext);
}
void truncations(const Bytes& b,const std::string& ext) {
    for(size_t i=0;i<b.size();++i) reject(Bytes(b.begin(),b.begin()+i),ext);
}
void save(const char* name,const Bytes& b) {
    std::ofstream out(name,std::ios::binary);
    require(bool(out.write((const char*)b.data(),b.size())));
}
void field(Bytes& b,int at,unsigned value) {
    for(int i=0;i<4;++i) b[at+i]=uint8_t(value>>(8*i));
}
int main() {
    const Bytes expected={240,20,40,0, 10,220,30,64, 20,60,230,128, 240,180,20,255};
    for(int origin:{0,16,32,48}) for(bool rle:{false,true}) {
        Bytes b(18);
        b[0]=1;b[2]=rle?10:2;b[12]=2;b[14]=2;b[16]=32;b[17]=origin|8;
        b.push_back(99);
        if(rle) b.push_back(3);
        for(int i=0;i<4;++i) {
            int k=4*(i^((origin&16)?1:0)^((origin&32)?0:2));
            for(int c:{2,1,0,3}) b.push_back(expected[k+c]);
        }
        auto p=decode(b,".tga");
        require(p.rgba==expected && p.bits==32 && p.alpha && p.width==2);
        truncations(b,".tga");
        if(origin==16 && rle) {
            save("grid.TGA",b);
            b[19]=0x84;reject(b,".tga");save("bad.tga",b);
            b[19]=0x83;b.resize(24);
            auto q=decode(b,".tga");
            require(q.at(0,1)[0]==240 && q.at(0,0)[1]==180);
            b[17]=16;
            require(decode(b,".tga").padding);
            b[17]=24;b[12]=255;b[13]=255;reject(b,".tga");
        }
    }
    Bytes gray(18);
    gray[2]=11;gray[12]=2;gray[14]=1;gray[16]=16;gray[17]=40;
    gray.insert(gray.end(),{129,7,65});
    save("gray-alpha.tga",gray);
    require(decode(gray,".tga").rgba==Bytes({7,7,7,65,7,7,7,65}));
    gray[2]=2;gray[16]=24;gray[17]=32;gray.resize(18);
    gray.insert(gray.end(),{3,2,1,6,5,4});
    require(decode(gray,".tga").rgba==Bytes({1,2,3,255,4,5,6,255}));
    gray.resize(44+6);const char sign[]="TRUEVISION-XFILE.";
    for(int i=0;i<18;++i) gray[32+i]=sign[i];
    require(!decode(gray,".tga").alpha);
    Bytes bmp(54);
    bmp[0]='B';bmp[1]='M';bmp[10]=54;bmp[14]=40;bmp[18]=1;bmp[22]=2;
    bmp[26]=1;bmp[28]=24;
    bmp.insert(bmp.end(),{3,2,1,0,6,5,4,0});field(bmp,2,unsigned(bmp.size()));
    save("row.bmp",bmp);
    auto p=decode(bmp,".bmp");
    require(!p.alpha && p.rgba==Bytes({4,5,6,255,1,2,3,255}));
    truncations(bmp,".bmp");
    field(bmp,22,0xfffffffe);
    require(decode(bmp,".bmp").at(0,0)[0]==1);
    bmp[28]=32;
    require(decode(bmp,".bmp").padding && !decode(bmp,".bmp").alpha);
    bmp.insert(bmp.begin()+54,68,0);bmp[10]=122;bmp[14]=108;bmp[30]=3;
    field(bmp,2,unsigned(bmp.size()));
    for(int i=0;i<4;++i) field(bmp,54+i*4,255u<<(8*(i==3?3:2-i)));
    require(decode(bmp,".bmp").alpha && decode(bmp,".bmp").at(0,0)[3]==0);
    bmp[10]=50;reject(bmp,".bmp");
    save("grid.png",rgbaFile);save("flat.jpg",jpegFile);
#ifdef FACET_RASTER_CODEC
    auto a=load("grid.png",".png");
    require(a.alpha && a.bits==32 && a.rgba==Bytes({240,20,40,0,10,220,30,128}));
    auto t=decode(indexedFile,".png");
    require(t.bits==8 && t.alpha && t.rgba==Bytes({1,2,3,0,4,5,6,255}));
    auto j=decode(jpegFile,".jpg");
    require(!j.alpha && j.width==8 && j.bits==24 && std::abs(int(j.rgba[0])-40)<4 && std::abs(int(j.rgba[2])-180)<4 && j.rgba[3]==255);
    truncations(rgbaFile,".png");truncations(jpegFile,".jpeg");
    auto damaged=rgbaFile;damaged[42]^=1;reject(damaged,".png");
    reject(jpegFile,".png");reject(rgbaFile,".jpeg");
#else
    reject(rgbaFile,".png");reject(jpegFile,".jpg");
#endif
    std::cout<<"raster OK\n";
}
