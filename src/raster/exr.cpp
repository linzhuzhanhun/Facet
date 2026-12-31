#include "image.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace raster {
Bytes runExr(const Bytes&);
namespace {
void record(FloatStats& s,float v) {
    if(std::isnan(v)) ++s.nan;
    else if(std::isinf(v)) {if(v<0) ++s.negInf;else ++s.posInf;}
    else {
        s.low=s.finite?std::min(s.low,v):v;
        s.high=s.finite?std::max(s.high,v):v;
        ++s.finite;
        if(v<0) ++s.negative;
    }
}
}
Picture openExr(const Bytes& b) {
    if(b.size()>(72u<<20)) throw Failure(Issue::Limit);
    auto out=runExr(b);
    if(out.size()<24) throw Failure(Issue::Exr);
    Picture p;
    int32_t h[6];
    std::memcpy(h,out.data(),24);
    int w=h[0],height=h[1],n=h[4],mask=h[5];
    if(w<1 || height<1 || w>8192 || height>8192 || w*height>4194304 ||
       h[2]<-1048576 || h[2]>1048576 || h[3]<-1048576 || h[3]>1048576 ||
       (n!=1 && n!=3 && n!=4) || mask<0 || mask>=(1<<n) ||
       out.size()!=24+size_t(w)*height*n*4) throw Failure(Issue::Exr);
    p.exr=true;p.width=w;p.height=height;p.bytes=b.size();
    p.originX=h[2];p.originY=h[3];p.components=n==1?1:3;p.alpha=n==4;
    p.format="EXR";
    for(int c=0;c<n;++c) {
        p.layout+=n==1?'Y':"RGBA"[c];
        bool full=mask&(1<<c);
        p.layout+=full?":F ":":H ";
        p.bits+=full?32:16;
    }
    p.layout+="("+std::to_string(h[2])+","+std::to_string(h[3])+")";
    p.linear.resize(size_t(w)*height*(n==1?3:n));
    for(int i=0;i<w*height;++i) for(int c=0;c<n;++c) {
        float v;
        std::memcpy(&v,out.data()+24+4*(i*n+c),4);
        record(p.stats[c+1],v);
        if(c<3) record(p.stats[0],v);
        if(n==1) std::fill_n(p.linear.data()+3*i,3,v);
        else p.linear[i*n+c]=v;
    }
    p.minimum=p.stats[0].low;p.maximum=p.stats[0].high;
    return p;
}
}
