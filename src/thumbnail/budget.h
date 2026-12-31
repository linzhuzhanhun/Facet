#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
namespace thumb {
// Preflight dimensions before raylib decoding, with aggregate per-model budgets.
struct Budget {
    size_t bytes=96u<<20,pixels=32u<<20;
    bool allow(const unsigned char* p,size_t n,const std::string& ext) {
        if(n<18 || n>bytes) return false;
        bytes-=n;
        auto be=[&](size_t i){return uint32_t(p[i])*256+p[i+1];};
        auto le=[&](size_t i){return uint32_t(p[i+1])*256+p[i];};
        uint32_t w=0,h=0;
        if(ext==".png" && n>=33 && be(0)==0x8950 && be(2)==0x4e47 && be(12)==0x4948 && be(14)==0x4452) {
            w=(be(16)<<16)|be(18);h=(be(20)<<16)|be(22);
        } else if(ext==".bmp" && n>=54 && be(0)==0x424d && le(14)>=40) {
            w=le(18)|(le(20)<<16);h=le(22)|(le(24)<<16);
            if(h>>31) h=0u-h;
        } else if(ext==".tga" && p[1]==0 && (p[2]==2 || p[2]==3 || p[2]==10 || p[2]==11)) {
            w=le(12);h=le(14);
        } else if((ext==".jpg" || ext==".jpeg") && be(0)==0xffd8) {
            size_t i=2;
            while(i+4<=n && p[i]==255) {
                while(i<n && p[i]==255) ++i;
                if(i+3>n) return false;
                auto code=p[i++];
                auto len=be(i);
                if(len<2 || len>n-i || code==0xda) return false;
                if(code>=0xc0 && code<=0xc2 && len>=8) {h=be(i+3);w=be(i+5);break;}
                i+=len;
            }
        }
        if(!w || !h || w>8192 || h>8192 || w*h>pixels) return false;
        pixels-=w*h;return true;
    }
};
}
