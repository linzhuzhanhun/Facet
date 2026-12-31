#pragma once
#include "ui.h"

namespace humanref {
inline const char* vocabulary=zh::add("人比 · 假定视口模型旁关闭场景未标定固定参照非测量地面透视轮廓定位投影不足单位或上轴未知超出视野");
constexpr Color gold{255,201,101,255}, dark{19,26,34,255};

// Input bounds are always from the rest scene. Both anchors stay in rest space.
inline Vector3 origin(const Bounds& b){
    return {-.25f,float(-.5*b.height()/b.span),0};
}
// Fixed world orientation. Project a low-poly volume so orbiting reveals its profile.
template<class Project> void figure(Project at){
    for(bool outline:{true,false}){
        auto triangle=[&](Vector2 a,Vector2 b,Vector2 c){
            if((b.x-a.x)*(c.y-a.y)>(b.y-a.y)*(c.x-a.x))std::swap(b,c);
            DrawTriangle(a,b,c,gold);
        };
        auto strip=[&](float x,float y,float w,float u,float v,float r,float depth=1.f){
            Vector2 a{},b{};
            for(int i=0;i<=12;++i){
                float dx=cosf(i*PI/6),dz=sinf(i*PI/6)*depth;
                auto c=at(x+w*dx,y,w*dz),d=at(u+r*dx,v,r*dz);
                if(i){
                    if(outline){
                        DrawLineEx(a,c,3,dark);DrawLineEx(b,d,3,dark);DrawLineEx(c,d,3,dark);
                    }else{
                        triangle(a,b,c);triangle(b,c,d);
                        triangle(a,c,at(x,y,0));triangle(b,d,at(u,v,0));
                    }
                }
                a=c;b=d;
            }
        };
        strip(0,.47f,.086f,0,.62f,.068f,.72f);
        strip(0,.62f,.068f,0,.81f,.108f,.68f);
        strip(0,.81f,.108f,0,.85f,.03f,.68f);
        strip(0,.85f,.03f,0,.91f,.025f);
        for(int i=-4;i<4;++i){
            float a=i*PI/8,b=(i+1)*PI/8;
            strip(0,.934f+.066f*sinf(a),.049f*cosf(a),0,.934f+.066f*sinf(b),.049f*cosf(b),1.2f);
        }
        for (float s:{-1.f,1.f}) {
            strip(.065f*s,0,.032f,.055f*s,.04f,.019f);
            strip(.055f*s,.04f,.019f,.052f*s,.26f,.033f);
            strip(.052f*s,.26f,.033f,.043f*s,.5f,.043f);
            strip(.15f*s,.405f,.015f,.13f*s,.6f,.021f);
            strip(.13f*s,.6f,.021f,.097f*s,.81f,.023f);
        }
    }
}
inline void label(const char* s,int x,int y){
    DrawRectangleRounded({float(x),float(y),float(ui::length(s,15)+20),26},.38f,5,dark);
    ui::text(s,x+10,y+4,15,gold);
}
inline void ring(Vector2 p){
    DrawCircleLines(int(p.x),int(p.y),10,dark);
    DrawCircleLines(int(p.x),int(p.y),9,gold);
}
inline void draw(Vector3 foot,double height,const Controls& c,double halfWidth,double halfDepth,bool assumed=false,Vector2* locator=nullptr){
    if(c.human==Reference::Off||c.maps||c.uv||c.inspect)return;
    if(!(height>0&&std::isfinite(height))){
        label("人比 · 单位或上轴未知",22,430);
        return;
    }
    bool beside=c.human==Reference::Beside;
    if(beside){
        // Outside both front and left rest faces. Clearance scales with
        // model span, not with camera distance or the edited pose.
        foot.x=float(-halfWidth-std::max(.15,.24*height));
        foot.z=float(halfDepth+std::max(.24,.08*height));
    }
    auto cam=c.camera();

    Vector3 side{cosf(c.yaw),0,-sinf(c.yaw)};
    auto dir=c.direction();
    double depth=Vector3DotProduct(Vector3Subtract(cam.position,foot),dir);
    if(depth-std::max(0.,height*dir.y)-.2*height<=.01||height>10000){
        label("人比 · 超出视野",22,430);return;
    }
    auto up=Vector3CrossProduct(dir,side);
    float cx=GetScreenWidth()*.5f,cy=GetScreenHeight()*.5f;
    float focal=cy/tanf(cam.fovy*DEG2RAD*.5f);
    auto project=[&](float x,float y,float z=0){
        auto v=Vector3Subtract(Vector3Add(foot,Vector3Scale({x,y,z},float(height))),cam.position);
        float scale=-focal/Vector3DotProduct(v,dir);
        return Vector2{cx+scale*Vector3DotProduct(v,side),cy-scale*Vector3DotProduct(v,up)};
    };
    auto f=project(0,0),h=project(0,1);
    float pixels=Vector2Distance(f,h);
    if(!std::isfinite(pixels)||pixels>8000||f.x<8||f.x>2*cx-8||f.y<55||f.y>2*cy-60){
        label("人比 · 超出视野",22,430);return;
    }
    if(pixels>=1)figure(project);
    auto caption=[&](const char* suffix){
        return TextFormat("%s %.5g %s%s%s%s",beside?"模型旁":"地面",1.8/lengths::meters[c.units.display],
            c.units.symbol(),assumed?" · 假定 ":"",assumed?lengths::symbols[c.units.assumed]:"",suffix);
    };
    if(pixels<24){
        int x=int(f.x),y=int(f.y);
        ring(f);
        if(locator)*locator=f;
        bool leftSide=x>2*cx-265||(beside&&x>222&&x<cx);
        int left=leftSide?x-212:x+28;
        int top=y>2*cy-175?y-56:y+19;
        Vector2 end{float(leftSide?left+120:left),float(top+13)};
        auto start=Vector2Add(f,Vector2Scale(Vector2Normalize(Vector2Subtract(end,f)),10));
        DrawLineEx(start,end,3,dark);DrawLineEx(start,end,1,gold);
        auto captionText=caption(pixels<1?" · 不足 1 px":" · 定位");
        label(captionText,std::max(4,std::min(left,GetScreenWidth()-ui::length(captionText,15)-24)),top);
    }else label(caption(" · 透视轮廓"),22,430);
}
inline void draw(const Scene& s,const Bounds& b,const Controls& c,Vector2* locator=nullptr){
    double meters=s.metersPerUnit.value_or(lengths::meters[c.units.assumed]);
    draw(origin(b),1.8/meters/b.span,c,(b.hi.x-b.lo.x)/(2*b.span),(b.hi.z-b.lo.z)/(2*b.span),!s.metersPerUnit,locator);
}
}
