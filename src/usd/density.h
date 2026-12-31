#pragma once
#include "model.h"
#include "uvcheck.h"
namespace usd::uvcheck {
struct Area {
    double world=0,raw=0;
    double ratio() const {
        if(!(world>0 && raw>0)) return 0;
        double r=raw/world;
        return std::isfinite(r)?r:0;
    }
};
inline Area area(const Model& m,int i,const Tri& uv) {
    auto p=[&](int k){return m.mesh.vertices[m.mesh.triangles[i][k]].p;};
    auto a=p(0),b=p(1),c=p(2);
    for(int k=0;k<3;++k) {b[k]-=a[k];c[k]-=a[k];}
    return {.5*std::hypot(b[1]*c[2]-b[2]*c[1],b[2]*c[0]-b[0]*c[2],b[0]*c[1]-b[1]*c[0]),
            .5*std::abs(side(uv[0],uv[1],uv[2]))};
}
struct Distribution {
    Area sum;
    double low=0,high=0;
    int least=-1,most=-1,excluded=0;
    void add(int i,Area a) {
        double r=a.ratio();
        if(!r) {++excluded;return;}
        if(least<0 || r<low) {least=i;low=r;}
        if(most<0 || r>high) {most=i;high=r;}
        sum.raw+=a.raw;
        sum.world+=a.world;
    }
};
// Before addressing. Affine translation does not affect area.
inline double density(Area a,double meters,const Link& link,const ImageData& img) {
    if(link.reason || link.image==127 || !(meters>0) || !img.width || !img.height) return 0;
    auto& t=link.matrix;
    double det=std::abs(t[0]*t[3]-t[1]*t[2]);
    double d=std::sqrt(a.ratio()*det*img.width*img.height)/meters;
    return std::isfinite(d)?d:0;
}
}
