#pragma once
#include "model.h"
#include <algorithm>
namespace usd {
// Same framing and two-sided ray test as the static and Web3D views.
// Ranges are visible world-space samples, including instance transforms.
struct Framing {
    using P=static3d::Vec;
    P center{};
    double span=0;
    Framing(P low,P high) {
        for(int k=0;k<3;++k) {
            center[k]=low[k]+(high[k]-low[k])*.5;
            span=std::max(span,high[k]-low[k]);
        }
    }
    P world(P p) const {
        for(int k=0;k<3;++k) p[k]=span?float((p[k]-center[k])/span):0;
        return p;
    }
};
struct Pick {
    using P=static3d::Vec;
    int part=-1,triangle=-1,link=-1;
    unsigned faces=0,triangles=0,rows=0;
    bool includes(const Model& m,int i) const {
        if(part<0) return false;
        auto& r=m.ranges[part];
        return size_t(i)>=r.first && size_t(i)<r.end && r.group(i)==r.group(triangle);
    }
    static P sub(P a,P b) {
        for(int i=0;i<3;++i) a[i]-=b[i];
        return a;
    }
    static P cross(P a,P b) {
        return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
    }
    static double dot(P a,P b) {return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
    void trace(const Session& session,const Model& m,const Framing& frame,P origin,P dir,double nearT,double farT) {
        *this={};
        for(int i=0;i<int(m.ranges.size());++i) {
            auto& range=m.ranges[i];
            for(size_t j=range.first;j<range.end;++j) {
                auto point=[&](int k){return frame.world(m.mesh.vertices[m.mesh.triangles[j][k]].p);};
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
                    part=i;
                    triangle=int(j);
                }
            }
        }
        bind(session,m);
    }
    void bind(const Session& session,const Model& m) {
        link=-1;faces=triangles=rows=0;
        if(part<0) return;
        auto& r=m.ranges[part];
        for(size_t i=r.first;i<r.end;++i) if(includes(m,int(i))) {
            ++triangles;
            size_t offset=i-r.first;
            if(!offset || r.faces[offset]!=r.faces[offset-1]) ++faces;
        }
        for(int i=0;i<int(session.links.size());++i) {
            auto& l=session.links[i];
            if(l.mesh==m.paths[r.path] && l.group==r.group(triangle)) {
                if(link<0) link=i;
                ++rows;
            }
        }
    }
};
}
