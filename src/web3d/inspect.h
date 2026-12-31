#pragma once
#include "model.h"

namespace web3d {
// Instance indices follow scene traversal. Triangle indices stay in the original mesh.
struct Inspection {
    using P=static3d::Vec;
    using UV=std::array<double,2>;
    std::vector<bool> hidden;
    int selected=-1,solo=-1,triangle=-1;
    bool ambiguous=false;
    P center{};
    double span=0;
    explicit Inspection(const Model& m):hidden(m.instances.size()) {
        for(int k=0;k<3;++k) {
            center[k]=m.mesh.low[k]+(m.mesh.high[k]-m.mesh.low[k])*.5;
            span=std::max(span,m.mesh.high[k]-m.mesh.low[k]);
        }
    }
    // Same float coordinates for rasterization and intersection.
    P world(P p) const {
        for(int k=0;k<3;++k) p[k]=float((p[k]-center[k])/span);
        return p;
    }
    bool visible(int i) const {return solo>=0?i==solo:!hidden[i];}
    void select(int i,int t=-1) {
        selected=i;
        triangle=t;
        ambiguous=false;
    }
    void isolate() {
        if(solo>=0) solo=-1;
        else if(selected>=0) solo=selected;
    }
    void toggle(int i) {
        if(solo>=0) return;
        hidden[i]=!hidden[i];
        if(hidden[i] && selected==i) select(-1);
    }
    void restore() {
        solo=-1;
        std::fill(hidden.begin(),hidden.end(),false);
    }
    static P sub(P a,P b) {
        for(int i=0;i<3;++i) a[i]-=b[i];
        return a;
    }
    static P cross(P a,P b) {
        return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
    }
    static double dot(P a,P b) {return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
    void pick(const Model& m,P origin,P dir,double nearT,double farT) {
        select(-1);
        for(int i=0;i<int(m.instances.size());++i) if(visible(i)) {
            auto& part=m.instances[i];
            for(size_t j=part.first;j<part.end;++j) {
                auto t=m.mesh.triangles[j];
                auto point=[&](int k){return world(m.mesh.vertices[t[k]].p);};
                auto a=point(0),e=sub(point(1),a),f=sub(point(2),a);
                auto h=cross(dir,f);
                double det=dot(e,h);
                if(det==0) continue;
                auto s=sub(origin,a);
                double u=dot(s,h)/det;
                if(u<0 || u>1) continue;
                auto q=cross(s,e);
                double v=dot(dir,q)/det;
                if(v<0 || u+v>1) continue;
                double d=dot(f,q)/det;
                if(d>=nearT && d<farT) {
                    farT=d;
                    select(i,int(j));
                }
            }
        }
    }
    void pickUV(const Model& m,UV p) {
        select(selected);
        if(selected<0 || !visible(selected)) return;
        auto& part=m.instances[selected];
        if(!part.uv) return;
        auto area=[](UV a,UV b,UV c) {
            return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
        };
        for(size_t i=part.first;i<part.end;++i) {
            auto t=m.mesh.triangles[i];
            auto a=m.corners[t[0]].uv,b=m.corners[t[1]].uv,c=m.corners[t[2]].uv;
            double d=area(a,b,c);
            if(!d || area(a,b,p)/d<0 || area(b,c,p)/d<0 || area(c,a,p)/d<0) continue;
            if(triangle>=0) {triangle=-1;ambiguous=true;return;}
            triangle=int(i);
        }
    }
};
}
