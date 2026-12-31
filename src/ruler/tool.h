#pragma once
#include "core.h"
#include "../ui.h"
#include "../view.h"

namespace ruler {
inline const char *help=zh::add("D 表面测距    左键两点    退格撤点    右键清除"),
    *first=zh::add("D 网格测距    左键取起点    右键清除    D 退出"),
    *second=zh::add("左键取终点    退格撤点    右键清除    D 退出"),
    *result=zh::add("直线 %.7g %s    ΔXYZ  %.6g  %.6g  %.6g    退格撤点    D 退出"),
    *unknown=zh::add("模型单位（未知）"),*miss=zh::add("未命中可见三角面，已保留端点"),
    *alpha=zh::add("此处可能透明，按 W 切到白模后重新取点"),
    *blocked=zh::add("测距暂停    请暂停动画、显示实体并关闭检查面板"),
    *budget=zh::add("无法测距，超出百万三角面或坐标范围");
struct Tool {
    bool on=false;
    Pair pair;
    size_t clip=0;
    double time=0;
    bool active=false;
    const char* notice=nullptr;
    double expires=0;
    void reset(){pair={};notice=nullptr;}
    void frame(bool moving,size_t index,double t){
        if(moving!=active||index!=clip||time!=t)reset();
        active=moving;clip=index;time=t;
    }
    void bar(const char* msg)const{
        DrawRectangle(10,438,940,29,ui::panel);
        ui::text(msg,18,444,16,ORANGE,922);
    }
    template<class Visit>
    void update(const Controls& c,double scale,const char* units,bool zUp,bool suspended,
                size_t triangles,Visit visit){
        if(!on)return;
        if(suspended){bar(blocked);return;}
        if(IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))reset();
        if(IsKeyPressed(KEY_BACKSPACE)){pair.undo();notice=nullptr;}
        if(triangles>1000000||!std::isfinite(scale)||scale<=0){bar(budget);return;}
        auto mouse=GetMousePosition();
        auto camera=c.camera();
        if(!IsKeyDown(KEY_F1)&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&mouse.x>=0&&mouse.x<960&&mouse.y>=130&&mouse.y<438){
            auto ray=GetScreenToWorldRay(mouse,camera);
            Hit hit{ray,-Vector3DotProduct(ray.direction,c.direction()),rlGetCullDistanceNear(),rlGetCullDistanceFar()};
            visit(hit);
            notice=!hit.found?miss:hit.ambiguous?alpha:nullptr;
            if(!notice)pair.add(hit.point);
            else expires=GetTime()+2;
        }
        // Screen annotations remain visible through the mesh when orbiting.
        auto project=[&](Vector3 v,Vector2& p){
            double depth=Vector3DotProduct(Vector3Subtract(camera.position,v),c.direction());
            if(!(depth>=rlGetCullDistanceNear()&&depth<=rlGetCullDistanceFar()))return false;
            p=GetWorldToScreen(v,camera);
            return std::isfinite(p.x)&&std::isfinite(p.y)&&p.x>=0&&p.x<960&&p.y>=54&&p.y<530;
        };
        Vector2 a{},b{};
        bool one=pair.count&&project(pair.a,a),two=pair.count==2&&project(pair.b,b);
        constexpr Color ink{255,213,55,255};
        if(one&&two)DrawLineEx(a,b,2,ink);
        if(one)DrawCircleV(a,5,ink);
        if(two)DrawCircleV(b,5,ink);
        if(notice&&GetTime()<expires)bar(notice);
        else if(pair.count<2)bar(pair.count?second:first);
        else{
            auto v=delta(pair.a,pair.b,scale,zUp);
            bar(std::isfinite(v.length())?TextFormat(result,v.length(),units,v.x,v.y,v.z):budget);
        }
    }
    void mesh(const Controls& c,const Scene& s,const View& view,bool suspended,
              const std::vector<unsigned char>* both=nullptr,bool raw=false,bool fbx=false){
        std::string symbol=c.units.symbol();
        if(!s.metersPerUnit)symbol+=std::string(" (假定 ")+lengths::symbols[c.units.assumed]+")";
        update(c,view.bounds.span*c.units.scale(s.metersPerUnit),symbol.c_str(),false,
               suspended||c.maps||c.uv||(fbx&&c.inspect),s.surfaces.size(),[&](Hit& hit){
            for(size_t i=0;i<s.surfaces.size();i++){
                auto& f=s.surfaces[i];
                bool uncertain=false;
                if(!c.white&&!raw){
                    if(c.vertex&&f.colors){
                        for(int k=0;k<3;k++)uncertain|=!c.vertexChannel&&s.attributes[i*3+k].color.a<1;
                    }else if(!c.vertex){
                        if(!fbx&&f.base.a==0)continue;
                        uncertain=f.base.a<1||(fbx&&f.texture>=0&&f.imageAlpha!=ImageAlpha::Opaque);
                    }
                }
                auto p=view.points.data()+3*i;
                hit.offer(p[0],p[1],p[2],c.both||(both&&(*both)[i]),uncertain);
            }
        });
    }
};
}
