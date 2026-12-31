#pragma once
#include "layout.h"
#include <utility>
namespace shell {
namespace tour {
constexpr Color lime{205,252,116,255},lilac{177,161,255,255},ink{22,23,31,255},
    pale{243,244,250,255},muted{179,181,199,255},line{64,66,84,255};
inline const char *intro=zh::add("欢迎使用"),*hero=zh::add("从一个模型开始"),
    *hint=zh::add("把文件拖到窗口里，立即查看。"),
    *hint2=zh::add("也可以先用两步熟悉模型视口。"),
    *start=zh::add("开始引导"),*skip=zh::add("跳过"),*done=zh::add("进入视口"),
    *back=zh::add("上一步"),*next=zh::add("下一步"),*fallback=zh::add("偏好无法保存，本次设置仅在当前窗口生效"),
    *again=zh::add("可在 H 帮助中重新打开"),*keys=zh::add("左右键翻页    Enter 继续    Esc 跳过"),
    *navigation=zh::add("观察模型"),*inspect=zh::add("检查表面"),
    *navNote=zh::add("在模型视口中调整视角，原文件保持不变。"),
    *inspectNote=zh::add("在 FBX 中切换显示方式，再按一次即可关闭。"),
    *navKeys[]={"",zh::add("中键拖动"),zh::add("Shift + 中键"),zh::add("滚轮"),"F"},
    *navLabels[]={"",zh::add("环绕模型"),zh::add("平移视图"),zh::add("拉近或推远"),zh::add("重新聚焦")},
    *checkKeys[]={"","W","Z","Q","T"},
    *checkLabels[]={"",zh::add("白模，观察体块"),zh::add("线框，检查三角面"),zh::add("显示源角点法线"),zh::add("查看贴图清单")};
inline void stroke(Vector2 a,Vector2 b,Color c,float w=1.3f){DrawLineEx(a,b,w,c);}
inline void pill(int x,int y,int w,int h,Color c){
    DrawRectangleRounded({float(x),float(y),float(w),float(h)},.45f,8,c);
}
inline void fill(Vector2 a,Vector2 b,Vector2 c,Color color){
    if((b.x-a.x)*(c.y-a.y)>(c.x-a.x)*(b.y-a.y))std::swap(a,b);
    DrawTriangle(a,b,c,color);
}
// An original layered terrain study, drawn entirely with raylib primitives.
inline void landscape(int page){
    const int n=12;
    auto at=[](float i,float j,float h){return Vector2{704+(i-j)*15,271+(i+j-12)*7.6f-h};};
    for(int j=-2;j<=14;++j){
        for(int i=-2;i<=14;++i)DrawCircleV(at(i,j,-96),1.3f,{74,75,95,255});
    }
    for(auto p:{at(0,12,0),at(12,0,0),at(12,12,0)})
        for(int y=0;y<100;y+=8)stroke({p.x,p.y+y},{p.x,p.y+y+4},muted,1);
    for(int z:{-92,-44}){
        Vector2 a=at(0,0,z),b=at(n,0,z),c=at(n,n,z),d=at(0,n,z);
        Color light=z==-92?Color{75,71,127,255}:Color{133,115,220,255};
        Color shade=z==-92?Color{48,45,88,255}:Color{83,69,154,255};
        auto down=[](Vector2 p){return Vector2{p.x,p.y+11};};
        fill(d,c,down(c),light);fill(d,down(c),down(d),light);
        fill(c,b,down(b),shade);fill(c,down(b),down(c),shade);
        fill(a,b,c,ink);fill(a,c,d,ink);
        for(int i=0;i<=n;i++){
            auto col=i%3?Fade(lilac,.32f):lilac;
            stroke(at(i,0,z),at(i,n,z),col,1);stroke(at(0,i,z),at(n,i,z),col,1);
        }
    }
    auto top=[&](float i,float j){
        auto peak=[&](float x,float y,float s){return std::exp(-((x-i)*(x-i)+(y-j)*(y-j))/s);};
        float h=16+121*peak(5,4,8)+64*peak(9,7,5)+40*peak(3,9,4);
        return at(i,j,h);
    };
    for(int i=0;i<n;i++)for(int j=0;j<n;j++){
        auto a=top(i,j),b=top(i+1,j),c=top(i+1,j+1),d=top(i,j+1);
        auto face=[&](Vector2 p,Vector2 q,Vector2 r){
            float k=std::clamp(.56f+((q.y-p.y)-(r.y-q.y))*.016f+.001f*(240-p.y),.06f,1.f);
            Color color=ColorLerp({41,89,74,255},lime,k);
            fill(p,q,r,page==2?Color{39,45,56,255}:color);
            for(auto edge:{std::pair{p,q},std::pair{q,r},std::pair{r,p}})
                stroke(edge.first,edge.second,page==2?lime:Fade(ink,.38f),.78f);
        };
        face(a,b,c);face(c,d,a);
    }
    if(page==1){
        DrawEllipseLines(704,283,212,123,lilac);
        DrawCircle(916,283,6,lime);DrawCircle(492,283,6,lime);
    }
    if(page==2)for(int i=2;i<n;i+=3)for(int j=2;j<n;j+=3){
        auto p=top(i,j);stroke(p,{p.x+7,p.y-29},lilac,2);
        DrawCircleV(p,2.6f,pale);
    }
}
}
struct Welcome {
    bool browse=false;
    int page=-1;
    bool open()const{return page>=0;}
    void show(){page=0;SetExitKey(KEY_NULL);}
    void close(){page=-1;SetExitKey(KEY_ESCAPE);}
    bool draw(Font heading){
        using namespace tour;
        ClearBackground(ink);
        DrawRectangleGradientH(0,0,960,600,ink,{38,37,57,255});
        DrawLine(50,88,910,88,line);
        DrawLine(50,511,910,511,line);
        for(int i=0;i<3;i++)stroke({float(50+9*i),float(60-5*i)},{float(58+9*i),34},lime,5);
        ui::text("F A C E T",94,30,24,pale);
        ui::text(TextFormat("0%i   /   03",page+1),816,37,16,muted);
        landscape(page);
        ui::text(page==0?intro:page==1?"NAVIGATION":"INSPECTION",52,129,16,lime);
        DrawTextEx(heading.texture.id?heading:ui::current,!page?hero:page==1?navigation:inspect,{49,159},46,0,pale);
        ui::text(!page?hint:page==1?navNote:inspectNote,52,230,18,muted);
        if(!page){
            ui::text(hint2,52,262,18,muted);
            ui::text("FBX     /     OBJ     /     glTF     /     GLB",52,335,16,lilac);
        }else for(int j=1;j<=4;++j){
            int y=242+37*j;
            auto key=page==1?navKeys[j]:checkKeys[j];
            pill(52,y,115,29,{54,55,73,255});
            ui::text(key,109-ui::length(key,15)/2,y+4,15,pale);
            ui::text(page==1?navLabels[j]:checkLabels[j],188,y+4,16,pale);
        }
        auto button=[](int x,int width,const char* title,bool primary){
            bool hover=CheckCollisionPointRec(GetMousePosition(),{float(x),449,float(width),44});
            pill(x,449,width,44,primary?(hover?pale:lime):hover?line:Color{46,47,62,255});
            ui::text(title,x+(width-ui::length(title,17))/2,461,17,primary?ink:pale);
            return hover&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        };
        browse=!page&&button(324,180,"打开文件  Ctrl+O",false);
        bool go=button(52,153,page==0?start:page==1?next:done,true);
        bool prev=page&&button(218,106,back,false);
        bool leave=button(page?336:218,87,skip,false);
        ui::text(keys,52,540,15,muted);
        ui::text(again,684,540,15,muted);
        if(leave||IsKeyPressed(KEY_ESCAPE))return true;
        if(go||IsKeyPressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER)||IsKeyPressed(KEY_RIGHT)){
            if(page==2)return true;
            ++page;
        }else if(page&&(prev||IsKeyPressed(KEY_LEFT)))--page;
        return false;
    }
};
}
