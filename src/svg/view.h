#pragma once
#include "../ui.h"
#include "document.h"
#include <cstring>
namespace svg {
inline const char* disabled=zh::add("此版本未启用 SVG，请使用启用 Expat 和 Cairo 的版本");
inline const char* errors[]={
    zh::add("SVG 文件、路径参数或 XML 无效"),
    zh::add("SVG 禁止脚本、引用、URL、DTD 和实体"),
    zh::add("SVG 不支持该元素或样式，包括文字、渐变、滤镜、裁剪和外部样式"),
    zh::add("SVG 文件、层级、坐标或路径复杂度超限"),
    zh::add("SVG 页面、几何尺寸或变换无效"),
    zh::add("SVG 缺少有效图形"),
    zh::add("SVG 绘制失败")};
inline const char *where=zh::add("  第 %i 行"),
    *summary=zh::add("SVG   图形 %i   路径 %u   组 %u   页面 %.6g × %.6g mm   %.4g 倍"),
    *range=zh::add("几何边界  X %.6g 至 %.6g    Y %.6g 至 %.6g mm   不含描边   %s"),
    *inferred=zh::add("推算页面"),*explicitSize=zh::add("指定页面"),
    *help=zh::add("滚轮缩放   中键平移   F 适配   左键两点测距   右键清除   曲线近似   页面外裁切"),
    *pointLabel=zh::add("页面  X %.6g   Y %.6g mm     96 dpi    +Y 朝下"),
    *distanceLabel=zh::add("距离 %.6g mm    dX %.6g    dY %.6g    %s"),
    *preview=zh::add("预览"),*locked=zh::add("已固定");
inline std::string message(const std::exception& e) {
#ifndef FACET_SVG
    (void)e;return disabled;
#else
    auto err=dynamic_cast<const Error*>(&e);
    if(!err) return errors[0];
    std::string msg=errors[int(err->issue)];
    if(err->line) msg+=TextFormat(where,err->line);
    return msg;
#endif
}
#ifndef FACET_SVG
struct View {
    explicit View(const std::string&) {throw Error();}
    void draw() {}
};
#else
class View {
    Document doc;
    Camera cam;
    Texture2D texture{};
    double fit;
    Point first{},second{};
    int clicks=0;
    bool failed=false;
    void refresh(Camera candidate) {
        auto pixels=render(doc,candidate);
        for(auto& p:pixels) {
            unsigned char rgba[]={uint8_t(p>>16),uint8_t(p>>8),uint8_t(p),255};
            std::memcpy(&p,rgba,4);
        }
        if(!texture.id) {
            Image image{pixels.data(),width,height,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            texture=LoadTextureFromImage(image);
            if(!texture.id) throw Error(Issue::Render);
        } else UpdateTexture(texture,pixels.data());
        cam=candidate;
    }
    Camera home() const {return {fit,(width-doc.width*fit)/2,(height-doc.height*fit)/2};}
public:
    explicit View(const std::string& path):doc(load(path)),fit(std::min(920/doc.width,418/doc.height)) {
        refresh(home());
    }
    ~View(){if(texture.id) UnloadTexture(texture);}
    View(const View&)=delete;
    View& operator=(const View&)=delete;
    void draw() {
        Point mouse{double(GetMouseX()),double(GetMouseY()-74)};
        bool inside=mouse.x>=0 && mouse.x<width && mouse.y>=0 && mouse.y<height;
        Camera next=cam;
        if(inside) {
            double wheel=GetMouseWheelMove();
            if(wheel) next.zoom(mouse,std::clamp(cam.scale*std::pow(1.2,wheel),fit/4,fit*64));
            if(IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
                auto delta=GetMouseDelta();next.x+=delta.x;next.y+=delta.y;
            }
        }
        if(actions::formatKey(KEY_F)) next=home();
        next.x=std::clamp(next.x,16-doc.width*next.scale,width-16.);
        next.y=std::clamp(next.y,16-doc.height*next.scale,height-16.);
        if(cam.scale!=next.scale || cam.x!=next.x || cam.y!=next.y) {
            try {refresh(next);failed=false;} catch(const std::exception&){failed=true;}
        }
        if(IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) clicks=0;
        auto p=cam.local(mouse);
        if(inside && actions::canvasClick()) {
            if(clicks==1) {second=p;clicks=2;}
            else {first=p;clicks=1;}
        }
        DrawTexture(texture,0,74,WHITE);
        DrawRectangle(0,0,width,74,ui::panel);
        DrawRectangle(0,524,width,76,ui::panel);
        auto b=doc.bounds;
        ui::text(TextFormat(summary,int(doc.shapes.size()),doc.paths,doc.groups,doc.width*mm,doc.height*mm,cam.scale/fit),16,9,18,ui::accent);
        ui::text(TextFormat(range,b.x0*mm,b.x1*mm,b.y0*mm,b.y1*mm,doc.inferred?inferred:explicitSize),16,40,16,LIGHTGRAY);
        if(clicks) {
            auto q=clicks==1?p:second;
            auto a=cam.screen(first),z=cam.screen(q);
            BeginScissorMode(0,74,width,height);
            Vector2 from{float(a.x),float(a.y+74)},to{float(z.x),float(z.y+74)};
            DrawLineEx(from,to,4,DARKGRAY);
            DrawLineEx(from,to,2,ORANGE);
            DrawCircleV(from,4,ORANGE);DrawCircleV(to,4,ORANGE);
            EndScissorMode();
            double dx=(q.x-first.x)*mm,dy=(q.y-first.y)*mm;
            ui::text(TextFormat(distanceLabel,std::hypot(dx,dy),dx,dy,clicks==1?preview:locked),16,534,18,ORANGE);
        } else ui::text(TextFormat(pointLabel,p.x*mm,p.y*mm),16,534,18,ui::accent);
        ui::text(failed?errors[6]:help,16,567,16,RAYWHITE);
    }
};
#endif
}
