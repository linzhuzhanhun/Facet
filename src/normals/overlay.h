#pragma once
#include "../commands.h"
#include "source.h"
#include "../ui.h"
#include "../view.h"

namespace cornerlines {
inline const char *help=zh::add("Q 源角点法线    保留硬边    超过两万角点抽样"),
    *summary=zh::add("Q 源角点法线 %i / %i    采样步长 %i    缺失或无效跳过"),
    *tooLarge=zh::add("Q 源角点法线不可用，FBX 角点绑定超限或缺失"),
    *none=zh::add("Q 采样处无有效源法线    未生成替代法线");
struct Overlay {
    bool on=false;
    size_t total=0,drawn=0,step=1;
    std::vector<Point> rest;
    void poll(){if(actions::pressed(actions::corners))on=!on;}
    void draw(const View& view,const std::vector<Point>& normals,bool compact=false,
              const placement::Pose& pose={}){
        if(!on)return;
        total=drawn=0;
        step=stride(view.points.size());
        size_t count=(view.points.size()+step-1)/step;
        if(normals.size()!=(compact?count:view.points.size()))return;
        total=count;
        Direction transform(pose);
        for(size_t i=0;i<view.points.size();i+=step){
            auto n=transform(normals[compact?i/step:i]);
            if(!n.x&&!n.y&&!n.z)continue;
            auto a=view.points[i];
            auto b=Vector3Add(a,Vector3{float(.065*n.x),float(.065*n.y),float(.065*n.z)});
            DrawLine3D(a,b,{255,86,220,255});
            ++drawn;
        }
    }
    void note()const{
        if(!on)return;
        DrawRectangle(12,184,490,24,ui::panel);
        ui::text(!total?tooLarge:!drawn?none:TextFormat(summary,int(drawn),int(total),int(step)),
                 18,188,15,drawn?RAYWHITE:ORANGE,478);
    }
};
}
