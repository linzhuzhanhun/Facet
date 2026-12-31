#pragma once
#include <raylib.h>
#include <raymath.h>
#include <cmath>

namespace ruler {
struct Delta {
    double x,y,z;
    double length()const{return std::hypot(x,y,z);}
};
// Subtract in render space first. The immutable loading span, not the current
// deformed bounding box, undoes normalization without adding a large origin.
inline Delta delta(Vector3 a,Vector3 b,double scale,bool zUp){
    double x=(double(b.x)-a.x)*scale,y=(double(b.y)-a.y)*scale,z=(double(b.z)-a.z)*scale;
    return zUp?Delta{x,-z,y}:Delta{x,y,z};
}
struct Hit {
    Ray ray;
    double forward,nearZ,farZ;
    Vector3 point{};
    bool found=false,ambiguous=false;
    void offer(Vector3 a,Vector3 b,Vector3 c,bool both,bool uncertain=false){
        if(!both && Vector3DotProduct(ray.direction,Vector3CrossProduct(
                Vector3Subtract(b,a),Vector3Subtract(c,a)))>=0)return;
        auto h=GetRayCollisionTriangle(ray,a,b,c);
        double depth=h.distance*forward;
        if(!h.hit || !(depth>=nearZ && depth<farZ))return;
        farZ=depth;point=h.point;found=true;ambiguous=uncertain;
    }
};
struct Pair {
    Vector3 a{},b{};
    int count=0;
    void add(Vector3 p){
        if(count==1){b=p;count=2;}
        else{a=p;count=1;}
    }
    void undo(){if(count)--count;}
};
}
