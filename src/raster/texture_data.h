#pragma once
#include "image.h"
namespace raster {
enum class Kind {RGBA,BGRA,BC1,BC2,BC3,BC4,BC5,BC7,BC6};
inline bool validBC6(unsigned prefix) {return (prefix&19)!=19;}
struct Level {unsigned w,h;size_t offset,slice=0;};
struct TextureData {
    Bytes file;
    std::vector<Level> levels;
    Kind kind=Kind::RGBA;
    unsigned block=0,layers=1,faces=1;
    size_t stride=0,sourceBytes=0;
    unsigned texel=4;
    bool ktx=false,zstd=false,flipX=false,flipY=false;
    std::string transfer,basis;
    // DDS stores one mip chain per slice. KTX2 groups all slices per mip.
    Level location(unsigned level,unsigned layer,unsigned face) const {
        if(level>=levels.size() || layer>=layers || face>=faces) throw Failure(Issue::Bad);
        Level l=levels[level];
        l.offset+=(size_t(layer)*faces+face)*(ktx?l.slice:stride);
        return l;
    }
    bool sign=false,srgb=false,dx10=false,opaque=false,x=false;
    const uint8_t* tile(const Level& l,unsigned bx,unsigned by) const {
        return file.data()+l.offset+size_t(by*((l.w+3)/4)+bx)*block;
    }
};
}
