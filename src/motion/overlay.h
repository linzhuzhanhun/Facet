#pragma once
#include "../commands.h"
#include "joints.h"
#include "../ui.h"
#include "../transform/core.h"

namespace joints {
inline const char *help=zh::add("J 骨骼叠加 / 仅骨骼 / 关闭    K 下一个关节    Shift+K 上一个"),
    *hint=zh::add("J 骨骼   %i 个关节"),*bad=zh::add("关节数据缺失、异常或超限，停用骨骼显示"),
    *title=zh::add("%s   关节 %i / %i   K 切换    节点 %i   %s"),
    *mix=zh::add("J 叠加"),*solo=zh::add("J 仅骨骼"),*root=zh::add("无上级关节"),
    *parent=zh::add("上级关节 %i   %s"),*meters=zh::add("米"),*units=zh::add("场景单位"),
    *position=zh::add("世界 XYZ   %.5g   %.5g   %.5g    %s");
struct Overlay {
    int mode=0;
    size_t selected=0;
    std::vector<Vector3> points;
    bool only()const{return mode==2;}
    void poll(const Rig& rig) {
        if(rig.incomplete || rig.list.empty())return;
        if(actions::pressed(actions::rig))mode=(mode+1)%3;
        if(mode && IsKeyPressed(KEY_K)) {
            bool back=IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT);
            selected=(selected+(back?rig.list.size()-1:1))%rig.list.size();
        }
    }
    // Draw in front of the mesh. Project joint markers at constant pixel radius.
    void draw(const Rig& rig,const std::vector<Point>* pose,const Bounds& bounds,
              const Controls& c,std::optional<double> unit,const placement::Pose& placement={}) {
        // Reserve the left column for both ground and screen reference labels.
        const int left=(c.human!=Reference::Off&&!only()&&!c.maps&&!c.uv&&!c.inspect)?270:16;
        const int width=std::min(550,660-left);
        if(rig.incomplete || (pose && pose->size()!=rig.list.size())) {
            ui::text(bad,left,408,15,ORANGE);return;
        }
        if(rig.list.empty())return;
        if(!mode) {
            ui::text(TextFormat(hint,int(rig.list.size())),left,435,15,ui::accent);return;
        }
        auto center=bounds.center();
        placement::Map transform(placement,center);
        points.resize(rig.list.size());
        Point world{};
        for(size_t i=0;i<points.size();i++) {
            auto p=transform.relative(pose?(*pose)[i]:rig.list[i].rest);
            if(i==selected)world={center.x+p[0],center.y+p[1],center.z+p[2]};
            for(auto& v:p) {
                v/=bounds.span;
                if(!(std::abs(v)<=1e6)){ui::text(bad,left,408,15,ORANGE);return;}
            }
            points[i]={float(p[0]),float(p[1]),float(p[2])};
        }
        auto camera=c.camera();
        BeginMode3D(camera);
        rlDisableDepthTest();
        for(size_t i=0;i<points.size();i++) {
            int p=rig.list[i].parent;
            if(p>=0)DrawLine3D(points[p],points[i],i==selected?ORANGE:ui::accent);
        }
        rlDrawRenderBatchActive();
        EndMode3D();
        auto marker=[&](size_t i) {
            auto d=Vector3DotProduct(Vector3Subtract(camera.position,points[i]),c.direction());
            if(d<rlGetCullDistanceNear() || d>rlGetCullDistanceFar())return;
            auto p=GetWorldToScreen(points[i],camera);
            if(p.x<0 || p.x>960 || p.y<0 || p.y>600)return;
            DrawCircleV(p,i==selected?6:4,BLACK);
            DrawCircleV(p,i==selected?5:3,i==selected?ORANGE:ui::accent);
        };
        for(size_t i=0;i<points.size();i++)if(i!=selected)marker(i);
        marker(selected);
        auto& j=rig.list[selected];
        DrawRectangle(left-4,393,width+12,72,ui::panel);
        ui::text(TextFormat(title,only()?solo:mix,int(selected+1),int(points.size()),int(j.node),j.name.c_str()),left+2,396,15,ORANGE,width);
        ui::text(j.parent<0?root:TextFormat(parent,j.parent+1,rig.list[j.parent].name.c_str()),left+2,418,15,ui::accent,width);
        double scale=unit.value_or(1.);
        ui::text(TextFormat(position,world.x*scale,world.y*scale,world.z*scale,unit?meters:units),left+2,440,15,RAYWHITE,width);
    }
};
}
