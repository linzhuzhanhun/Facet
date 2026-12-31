#pragma once
#include <memory>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace raster {
enum class Issue {Read,Bad,Limit,Unsupported,Codec,Gpu,Dds,Ktx,KtxDfd,KtxMeta,KtxZstd,BasisOff,BasisFailed,Hdr,HdrLimit,ExrOff,Exr,ExrWindow,ExrSampling,ExrChannels,ExrProfile,PngLimit};
struct Failure:std::runtime_error {
    Issue reason;
    explicit Failure(Issue i):std::runtime_error("image"),reason(i) {}
};
using Bytes=std::vector<uint8_t>;
struct TextureData;
struct FloatStats {float low=0,high=0;unsigned finite=0,nan=0,posInf=0,negInf=0,negative=0;};
struct Picture {
    std::shared_ptr<const TextureData> data;
    unsigned level=0,levels=1,components=3;
    unsigned layer=0,layers=1,face=0,faces=1;
    bool transcoded=false,snorm=false,alpha1=false;
    unsigned width=0,height=0,bits=0;
    size_t bytes=0;
    bool alpha=false,padding=false;
    std::string format,layout;
    bool exr=false;
    int originX=0,originY=0;
    std::array<FloatStats,5> stats{}; // combined color, R or Y, G, B, A
    std::vector<float> linear; // packed RGB(A), scalar Y expanded for display
    float minimum=0,maximum=0;
    const float* rgb(unsigned x,unsigned y) const {return linear.data()+(alpha?4:3)*(width*y+x);}
    std::vector<uint16_t> rgba16; // PNG only. rgba holds the rounded screen preview.
    const uint16_t* raw16(unsigned x,unsigned y) const {return rgba16.data()+4*(width*y+x);}
    Bytes rgba; // top left, straight alpha. Reserved X is separate from alpha.
    const uint8_t* at(unsigned x,unsigned y) const {return rgba.data()+4*(width*y+x);}
};
inline bool accepts(const std::string& ext) {
    return ext==".exr" || ext==".hdr" || ext==".ktx2" || ext==".dds" || ext==".png" || ext==".jpg" || ext==".jpeg" || ext==".tga" || ext==".bmp";
}
Picture openExr(const Bytes& bytes);
Picture openHdr(const Bytes& bytes);
Picture openKtx(Bytes bytes);
Picture openDds(Bytes bytes);
Picture surface(const Picture& source,unsigned level,unsigned layer,unsigned face);
Picture mip(const Picture& source,unsigned level);
std::array<double,2> sampleRG(const Picture& source,unsigned x,unsigned y);
Picture decode(Bytes bytes,const std::string& ext);
Picture load(const std::string& path,const std::string& ext);
}
