#pragma once
#include "ui.h"
#include <raymath.h>

namespace dimensions {
inline const char* words=zh::add("假定世界轴对齐包围盒整体尺寸单位未知长宽高米");
inline const char* help=zh::add("Shift+F5 整体尺寸 · 世界轴对齐包围盒");
constexpr Color ink{22,29,39,255};
constexpr Color axis[]={{255,158,143,255},{127,232,183,255},{136,199,255,255}};

// Pick one outer edge per axis. The numbers never use projected lengths.
inline void edges(const Bounds& b,const Bounds& base,Camera cam){
    auto o=base.center();
    auto forward=Vector3Normalize(Vector3Subtract(cam.target,cam.position));
    Vector2 p[8]{},mid{};
    for(int i=0;i<8;i++){
        Vector3 v{float(((i&1?b.hi:b.lo).x-o.x)/base.span),
                  float(((i&2?b.hi:b.lo).y-o.y)/base.span),
                  float(((i&4?b.hi:b.lo).z-o.z)/base.span)};
        if(Vector3DotProduct(Vector3Subtract(v,cam.position),forward)<=.011f)return;
        p[i]=GetWorldToScreen(v,cam);
        if(!(fabsf(p[i].x)<10000&&fabsf(p[i].y)<10000))return;
        mid=Vector2Add(mid,Vector2Scale(p[i],.125f));
    }
    for(int k=0;k<3;k++){
        int bit=1<<k;
        float best=-1;
        Vector2 a{},bEnd{},normal{};
        for(int i=0;i<8;i++)if(!(i&bit)){
            auto delta=Vector2Subtract(p[i|bit],p[i]);
            if(Vector2Length(delta)<20)continue;
            auto n=Vector2Normalize(Vector2{-delta.y,delta.x});
            float distance=Vector2DotProduct(n,Vector2Subtract(p[i],mid));
            if(distance<0){distance=-distance;n=Vector2Negate(n);}
            bool outer=true;
            for(auto q:p)if(Vector2DotProduct(n,Vector2Subtract(q,p[i]))>1)outer=false;
            auto start=Vector2Add(p[i],Vector2Scale(n,10));
            auto end=Vector2Add(p[i|bit],Vector2Scale(n,10));
            auto fits=[](Vector2 q){return q.x>12&&q.x<948&&q.y>83&&q.y<497;};
            if(!outer||!fits(start)||!fits(end)||distance<=best)continue;
            best=distance;a=start;bEnd=end;normal=Vector2Scale(n,5);
        }
        if(best<0)continue;
        auto stroke=[&](Vector2 l,Vector2 r){
            DrawLineEx(l,r,3,ink);DrawLineEx(l,r,1.5f,axis[k]);
        };
        stroke(a,bEnd);
        for(auto q:{a,bEnd})stroke(Vector2Subtract(q,normal),Vector2Add(q,normal));
    }
}
inline void draw(const Scene& s,const Bounds& b,const Bounds& base,const Controls& c,bool compact){
    if(!c.extents||c.maps||c.uv||c.inspect)return;
    edges(b,base,c.camera());
    double u=c.units.scale(s.metersPerUnit);
    std::string title=std::string("世界轴对齐包围盒 · ")+c.units.symbol();
    if(!s.metersPerUnit)title+=std::string(" (假定 ")+lengths::symbols[c.units.assumed]+")";
    const char* values[]={TextFormat("X 长 %.6g",(b.hi.x-b.lo.x)*u),
                          TextFormat("Y 高 %.6g",b.height()*u),
                          TextFormat("Z 宽 %.6g",(b.hi.z-b.lo.z)*u)};
    int width=ui::length(title,15)+28;
    for(auto v:values)width+=ui::length(v,15)+20;
    int x=compact?950-230:(960-width)/2,y=compact?60:46;
    DrawRectangleRounded({float(x),float(y),float(compact?230:width),float(compact?88:22)},.26f,5,ink);
    ui::text(title,x+12,y+2,15,RAYWHITE);
    x+=compact?12:ui::length(title,15)+32;
    for(int i=0;i<3;i++){
        if(compact)y+=21;
        ui::text(values[i],x,y+2,15,axis[i]);
        if(!compact)x+=ui::length(values[i],15)+20;
    }
}
}
