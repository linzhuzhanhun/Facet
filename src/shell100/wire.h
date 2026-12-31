#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace preview {
// Little endian. The parent keeps a private request copy and never trusts
// dimensions written by the worker. The payload is reused only after render.
constexpr uint32_t magic=0x31544653, limit=24u<<20, side=512;
enum Kind:uint32_t {FbxAuto=1,FbxWhite=2,Stl=3};
struct Header {
    uint32_t tag,kind,width,length,ready;
    bool valid()const{
        return tag==magic && kind>=FbxAuto && kind<=Stl && width && width<=side
            && length && length<=limit && !ready;
    }
    bool matches(const Header& in)const{
        return in.valid() && tag==magic && kind==in.kind && width==in.width
            && length==in.length && ready==1;
    }
};
static_assert(sizeof(Header)==20);
constexpr uint32_t capacity=sizeof(Header)+limit;
bool render(Header request,uint8_t* payload);
inline bool premultiplied(const uint8_t* data,uint32_t n){
    if(!n||n>side)return false;
    unsigned covered=0;
    for(unsigned i=0;i<n*n*4;i+=4){
        auto a=data[i+3];
        if(std::max({data[i],data[i+1],data[i+2]})>a)return false;
        covered|=a;
    }
    return covered!=0;
}
}
