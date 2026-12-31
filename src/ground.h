#pragma once
#include <raylib.h>
#include <rlgl.h>
#include <cmath>

namespace ground {
// The viewer uses the initial longest side as one scene unit. Keep the
// center and floor in that same rest frame even during playback or edits.
inline Color ink(Color bg,int delta){
    return {static_cast<unsigned char>(bg.r+delta),static_cast<unsigned char>(bg.g+delta),
            static_cast<unsigned char>(bg.b+delta),255};
}
inline bool background(Color pixel,Color bg,bool grid){
    int d=int(pixel.r)-bg.r;
    // MSAA blends a line with the background. Only accept neutral increments.
    return d>=0 && d<=(grid?34:0) && pixel.g-bg.g==d && pixel.b-bg.b==d;
}
inline void draw(Camera3D camera,float floor,int spacing,Color bg){
    if(!std::isfinite(floor))return;
    float step=spacing==0?.1f:spacing==1?.2f:.05f;
    int count=spacing==0?20:spacing==1?10:40;
    BeginMode3D(camera);
    rlDisableDepthMask();
    rlBegin(RL_LINES);
    for(int i=-count;i<=count;i++){
        Color c=ink(bg,i==0?34:i%5==0?23:11);
        rlColor4ub(c.r,c.g,c.b,255);
        float v=i*step;
        rlVertex3f(-2,floor,v);rlVertex3f(2,floor,v);
        rlVertex3f(v,floor,-2);rlVertex3f(v,floor,2);
    }
    rlEnd();
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    EndMode3D();
}
}
