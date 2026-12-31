#pragma once
#include "inspect.h"
#include "../input.h"

namespace cad {
// Conservative sphere around each world AABB. Include a guard band around
// the scissor rect (optical center 348,300). Never used for picking.
struct Frustum {
    Vector3 origin,forward,right,up;
    bool parallel;
    double width,height;
    explicit Frustum(Camera3D cam):origin(cam.position),parallel(cam.projection==CAMERA_ORTHOGRAPHIC) {
        forward=Vector3Normalize(Vector3Subtract(cam.target,origin));
        right=Vector3Normalize(Vector3CrossProduct(forward,cam.up));
        up=Vector3CrossProduct(right,forward);
        double pixel=parallel?cam.fovy/600.:std::tan(cam.fovy*std::acos(-1.)/360.)/300.;
        width=352*pixel;
        height=212*pixel;
    }
    bool outside(const Frame& frame,const Node& n) const {
        auto diagonal=diff(n.high,n.low);
        auto mid=diff(advance(n.low,diagonal,.5),frame.center);
        double r=std::sqrt(dot(diagonal,diagonal))*.5/frame.span+1e-5;
        Vector3 d=Vector3Subtract({float(mid[0]/frame.span),float(mid[1]/frame.span),
                                   float(mid[2]/frame.span)},origin);
        double farDepth=Vector3DotProduct(d,forward)+r;
        double scale=parallel?1.:farDepth;
        return farDepth<0 || std::abs(Vector3DotProduct(d,right))>r+width*scale
                          || std::abs(Vector3DotProduct(d,up))>r+height*scale;
    }
};
// Y-up presets. Keep the target and target-plane pixel scale on projection changes.
struct Navigation {
    enum Axis {Free,Front,Right,Top};
    Axis axis=Free;
    bool ortho=false;
    float yaw=0,pitch=0;
    void preset(Controls& ctl,Axis a) {
        axis=a;
        ortho=true;
        ctl.yaw=yaw=a==Right?PI*.5f:0;
        ctl.pitch=pitch=a==Top?PI*.5f:0;
    }
    Camera3D camera(const Controls& ctl) const {
        Vector3 out=ctl.direction(),up{0,1,0};
        if (axis==Front) out={0,0,1};
        if (axis==Right) out={1,0,0};
        if (axis==Top) {out={0,1,0}; up={0,0,-1};}
        float distance=ortho?std::max(2.65f,ctl.radius):ctl.radius;
        return {Vector3Add(ctl.target,Vector3Scale(out,distance)),ctl.target,up,
                ortho?2*ctl.radius*tanf(21*DEG2RAD):42.f,ortho?CAMERA_ORTHOGRAPHIC:CAMERA_PERSPECTIVE};
    }
    void focus(Controls& ctl,const Frame& frame,const Node& node) const {
        Vector3 half{};
        float* h[]={&half.x,&half.y,&half.z};
        float* t[]={&ctl.target.x,&ctl.target.y,&ctl.target.z};
        for (int k=0;k<3;++k) {
            *h[k]=float((node.high[k]-node.low[k])*.5/frame.span);
            *t[k]=float(((node.high[k]+node.low[k])*.5-frame.center[k])/frame.span);
        }
        auto cam=camera(ctl);
        auto out=Vector3Normalize(Vector3Subtract(cam.position,cam.target));
        auto right=Vector3Normalize(Vector3CrossProduct(cam.up,out));
        auto up=Vector3CrossProduct(out,right);
        float radius=.06f;
        // Usable half extents are 348 x 200 pixels with room for a margin.
        for (int i=0;i<8;++i) {
            Vector3 p{(i&1)?half.x:-half.x,(i&2)?half.y:-half.y,(i&4)?half.z:-half.z};
            float fit=std::max(std::abs(Vector3DotProduct(p,right))/310.f,
                               std::abs(Vector3DotProduct(p,up))/178.f)*300/tanf(21*DEG2RAD);
            float depth=ortho?0:Vector3DotProduct(p,out);
            radius=std::max(radius,depth+std::max(.02f,fit));
        }
        ctl.radius=radius;
    }
    void poll(Controls& ctl,const Frame& frame,const Model& m,int selected) {
        if (ctl.yaw!=yaw || ctl.pitch!=pitch) axis=Free;
        if (IsKeyPressed(KEY_KP_1)||IsKeyPressed(KEY_ONE)) preset(ctl,Front);
        if (IsKeyPressed(KEY_KP_3)||IsKeyPressed(KEY_THREE)) preset(ctl,Right);
        if (IsKeyPressed(KEY_KP_7)||IsKeyPressed(KEY_SEVEN)) preset(ctl,Top);
        if (IsKeyPressed(KEY_KP_5)||IsKeyPressed(KEY_FIVE)) ortho=!ortho;
        if (IsKeyPressed(KEY_HOME)) ctl.execute(Command::Focus);
        else if (selected>=0 && (actions::pressed(actions::binding(Command::Focus,false))||IsKeyPressed(KEY_KP_DECIMAL)))
            focus(ctl,frame,m.nodes[selected]);
    }
};
}
