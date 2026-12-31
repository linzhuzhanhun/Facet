#pragma once
#include "model.h"
#include <limits>

namespace cad {
inline Vec diff(Vec a,Vec b) {return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
inline Vec advance(Vec a,Vec v,double t) {return {a[0]+t*v[0],a[1]+t*v[1],a[2]+t*v[2]};}
inline double dot(Vec a,Vec b) {return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline Vec cross(Vec a,Vec b) {
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
struct Frame {
    Vec center{};
    double span=0;
    explicit Frame(const Model& m) {
        for (int k=0;k<3;++k) {
            center[k]=(m.low[k]+m.high[k])*.5;
            span=std::max(span,m.high[k]-m.low[k]);
        }
    }
};
using Triangle=std::array<Vec,3>;
inline Triangle triangle(const Node& n,const Part& part,size_t i) {
    auto ids=part.mesh.triangles[i];
    if (n.mirrored) std::swap(ids[1],ids[2]);
    auto vertex=[&](int j){return n.world(part.mesh.vertices[ids[j]].p);};
    return {vertex(0),vertex(1),vertex(2)};
}
struct Plane {
    int axis=-1;
    double value=0;
    bool reverse=false;
    double side(Vec p) const {
        if (axis<0) return -1;
        return reverse?value-p[axis]:p[axis]-value;
    }
    bool removed(const Node& n) const {return side(reverse?n.high:n.low)>0;}
};
struct Polygon {
    Vec p[4]{};
    int count=0;
    int edge=-1; // p[edge] -> next is a newly exposed cut edge
};
inline Polygon clip(const Triangle& tri,const Plane& plane) {
    Polygon out;
    if (plane.axis<0) {
        for (auto v:tri) out.p[out.count++]=v;
        return out;
    }
    bool outside=false;
    for (int i=0;i<3;++i) {
        auto a=tri[i],b=tri[(i+1)%3];
        double u=plane.side(a),v=plane.side(b);
        if (u<=0) out.p[out.count++]=a;
        else outside=true;
        if ((u<0 && v>0)||(u>0 && v<0)) {
            Vec point=advance(a,diff(b,a),u/(u-v));
            point[plane.axis]=plane.value;
            out.p[out.count++]=point;
        }
    }
    if (outside && out.count>=3) {
        for (int i=0;i<out.count;++i)
            if (plane.side(out.p[i])==0 && plane.side(out.p[(i+1)%out.count])==0)
                out.edge=i;
    }
    return out;
}
struct Sight {
    Vec eye,dir;
    double nearT=0,farT=std::numeric_limits<double>::infinity();
    bool overlaps(const Node& node,double far) const {
        double lo=nearT;
        for (int j=0;j<3;++j) {
            if (dir[j]==0) {
                if (eye[j]<node.low[j] || eye[j]>node.high[j]) return false;
                continue;
            }
            double a=(node.low[j]-eye[j])/dir[j],b=(node.high[j]-eye[j])/dir[j];
            lo=std::max(lo,std::min(a,b));
            far=std::min(far,std::max(a,b));
            if (lo>far) return false;
        }
        return true;
    }
};
struct Hit {int id=-1; Vec point{};};
inline Hit pick(const Model& m,const Sight& ray,const Plane& plane={}) {
    Hit result;
    double nearest=ray.farT;
    for (int i=0;i<int(m.nodes.size());++i) {
        auto& n=m.nodes[i];
        if (!n.visible || plane.removed(n) || !ray.overlaps(n,nearest)) {
            i=n.end-1;
            continue;
        }
        if (n.part<0) continue;
        auto& part=m.parts[n.part];
        for (size_t k=0;k<part.mesh.triangles.size();++k) {
            auto t=triangle(n,part,k);
            auto a=diff(t[1],t[0]),b=diff(t[2],t[0]),p=cross(ray.dir,b);
            double det=dot(p,a);
            if (std::abs(det)<=1e-13*std::sqrt(dot(a,a)*dot(b,b))) continue;
            auto s=diff(ray.eye,t[0]);
            double u=dot(s,p)/det;
            if (u<0 || u>1) continue;
            auto q=cross(s,a);
            double v=dot(ray.dir,q)/det;
            if (v<0 || u+v>1) continue;
            double distance=dot(b,q)/det;
            if (distance<ray.nearT || distance>=nearest) continue;
            Vec point=advance(ray.eye,ray.dir,distance);
            if (plane.side(point)>0) continue;
            nearest=distance;
            result={i,point};
        }
    }
    return result;
}
struct Measure {
    Hit a,b;
    int count=0;
    void add(Hit h) {
        if (h.id<0) return;
        if (count==1) {b=h; count=2;}
        else {a=h; count=1;}
    }
    Vec delta() const {return diff(b.point,a.point);}
    double length() const {return std::sqrt(dot(delta(),delta()));}
};
}
