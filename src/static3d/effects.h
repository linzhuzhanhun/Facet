#pragma once
#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>

namespace static3d {
// Use the mesh depth buffer. Quads face the camera and stay constant in pixels.
template<class Frame,class World>
void effects(Camera3D camera,const Frame& frame,World world,
             bool showPoints,bool showCurves,int pointSize) {
    auto emit=[](Vector3 p){rlVertex3f(p.x,p.y,p.z);};
    if(showCurves && !frame.strands.empty()) {
        rlBegin(RL_LINES);
        rlColor4ub(99,237,213,255);
        for(auto strand:frame.strands) {
            auto start=world(frame.controls[strand.first]),last=start;
            for(unsigned j=1;j<strand.count;++j) {
                emit(last);
                last=world(frame.controls[strand.first+j]);
                emit(last);
            }
            if(strand.closed) {emit(last); emit(start);}
        }
        rlEnd();
    }
    if(showPoints && !frame.points.empty()) {
        auto forward=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
        auto right=Vector3Normalize(Vector3CrossProduct(forward,camera.up));
        auto up=Vector3CrossProduct(right,forward);
        float scale=pointSize*tanf(camera.fovy*DEG2RAD*.5f)/GetScreenHeight();
        auto diagonal=Vector3Scale(Vector3Add(right,up),scale);
        auto other=Vector3Scale(Vector3Subtract(right,up),scale);
        rlBegin(RL_QUADS);
        rlColor4ub(255,191,95,255);
        for(auto& v:frame.points) {
            auto p=world(v);
            float depth=Vector3DotProduct(Vector3Subtract(p,camera.position),forward);
            if(depth<=0) continue;
            auto a=Vector3Scale(diagonal,depth),b=Vector3Scale(other,depth);
            emit(Vector3Subtract(p,a)); emit(Vector3Add(p,b));
            emit(Vector3Add(p,a)); emit(Vector3Subtract(p,b));
        }
        rlEnd();
    }
}
}
