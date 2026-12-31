#pragma once
#include "camera.h"
#include "../plots/read.h"
#include "../pcb/board.h"
#include "../ui.h"
#include <filesystem>
#include <fstream>

namespace dxf {
inline const char *plotTitle=zh::add("Gerber    %s    可见线段 %i"),
    *drillTitle=zh::add("Excellon    %s    可见线段 %i"),
    *plotInfo=zh::add("单文件    焊盘与钻孔仅示轮廓    范围按线中心和轮廓    I 详情"),
    *plotNote=zh::add("按光圈或钻头显隐，尺寸为毫米。圆弧离散显示，仅供查看。"),
    *plotBad=zh::add("第 %i 行数据、格式或单位无效，或文件超限"),
    *plotUnsupported=zh::add("第 %i 行含未支持的绘图或钻孔指令，无法可靠显示"),
    *pcbTitle=zh::add("KiCad PCB    顶视    %s    可见线段 %i"),
    *pcbFail=zh::add("KiCad 板文件无效、版本不支持、无可见几何或超限"),
    *pcbIssues=zh::add("焊盘与孔仅示轮廓    未绘制 %i 项    I 详情"),
    *pcbNotice=zh::add("仅基础板框和铜层，忽略铺铜、圆弧、丝印和复杂焊盘。"),
    *title=zh::add("DXF    二维模型空间    单位 %s    可见线段 %i"),
    *extent=zh::add("可见范围    X %.8g ~ %.8g    Y %.8g ~ %.8g"),
    *layerTitle=zh::add("图层    点击显隐"),*none=zh::add("无可见几何"),
    *help=zh::add("中键平移    滚轮缩放    F 适合窗口    M 测距    I 提示"),
    *guide=zh::add("左键选两点    自动捕捉端点与圆心    Shift 自由选点    右键清除"),
    *dist=zh::add("距离 %.9g %s    X 差 %.7g    Y 差 %.7g"),
    *issues=zh::add("跳过 %i 项    图纸空间 %i    I 详情"),
    *notice=zh::add("曲线离散显示，T 仅示文字插入点，标注不绘制。"),
    *style=zh::add("线型按实线显示，忽略透明度与线宽"),
    *approx=zh::add("部分索引色近似显示"),*unknown=zh::add("单位未指定或不支持，距离为图纸数值"),
    *detail=zh::add("跳过记录    行号与类型    PgUp / PgDn    %i / %i"),
    *limited=zh::add("只列出前 128 项"),*helpLayers=zh::add("滚轮浏览    A 全显"),
    *fail=zh::add("DXF 读取失败，请检查 ASCII 格式和数据"),
    *bad=zh::add("DXF 第 %i 行无效或超出限制"),*empty=zh::add("DXF 无支持的二维模型空间几何"),
    *binary=zh::add("不支持二进制 DXF"),*limit=zh::add("DXF 超出大小、坐标或展开上限");
inline std::string plotError(const Failure* e){
    return TextFormat(e&&std::string(e->what())=="unsupported"?plotUnsupported:plotBad,e?e->line:0);
}
inline std::string message(const Failure& e) {
    std::string why=e.what();
    if (why=="empty") return empty;
    if (why=="binary") return binary;
    if (why=="limit" || why=="range") return limit;
    return e.line?TextFormat(bad,e.line):fail;
}
inline Color color(int rgb) {return {static_cast<unsigned char>(rgb>>16),
    static_cast<unsigned char>(rgb>>8),static_cast<unsigned char>(rgb),255};}
inline Drawing load(const std::string& file,const std::string& ext) {
    auto p=std::filesystem::u8path(file);
    if (!std::filesystem::is_regular_file(p) || std::filesystem::file_size(p)>64*1024*1024)
        throw Failure(0,"limit");
    std::ifstream in(p,std::ios::binary);
    if(plots::accepts(ext))return plots::read(in,plots::drill(ext));
    return ext==".kicad_pcb"?pcb::parse(in):parse(in);
}
inline Scene glyphs(const Drawing& d) {
    Scene s;
    for (auto& layer:d.layers) s.hierarchy.push_back(layer.name);
    return s;
}
struct View {
    bool pcbMode,plotMode,holes;
    Drawing d;
    ui::Labels labels;
    Camera cam;
    int scroll=0,page=0,selected=0;
    bool measure=false,details=false,snapped=false;
    Point a,b,cursor;
    explicit View(const std::string& file,const std::string& ext=".dxf"):pcbMode(ext==".kicad_pcb"),plotMode(plots::accepts(ext)),holes(plots::drill(ext)),d(load(file,ext)),labels(glyphs(d)) {
        if (!labels.font.texture.id) throw std::runtime_error("font");
        cam.fit(d);
    }
    void poll() {
        Point mouse{double(GetMouseX()),double(GetMouseY())};
        double wheel=GetMouseWheelMove();
        bool click=actions::canvasClick();
        bool canvas=mouse.x>=0 && mouse.x<724 && mouse.y>=66 && mouse.y<538;
        if (actions::formatKey(KEY_I)) details=!details;
        if (actions::formatKey(KEY_M)) {measure=!measure; selected=0; details=false;}
        if (actions::formatKey(KEY_F)) cam.fit(d);
        if (actions::formatKey(KEY_A)) {for (auto& layer:d.layers) layer.visible=true; selected=0;}
        if (IsKeyPressed(KEY_PAGE_DOWN) && (page+1)*10<int(d.warnings.size())) ++page;
        if (IsKeyPressed(KEY_PAGE_UP) && page) --page;
        if (mouse.x>=724) {
            scroll=std::clamp(scroll-int(wheel*3),0,std::max(0,int(d.layers.size())-17));
            int id=scroll+(int(mouse.y)-48)/28;
            if (click && mouse.y>=48 && mouse.y<524 && id<int(d.layers.size())) {
                d.layers[id].visible=!d.layers[id].visible;
                selected=0;
            }
        }
        snapped=false;
        if (!canvas || details) return;
        if (wheel) cam.zoom(mouse,wheel);
        if (IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
            auto delta=GetMouseDelta();
            cam.pan({delta.x,delta.y});
        }
        if (measure) {
            cursor=(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT))?cam.world(mouse):cam.snap(d,mouse,snapped);
            if (click) {
                if (selected==1) {b=cursor; selected=2;}
                else {a=b=cursor; selected=1;}
            }
            if (selected==1) b=cursor;
            if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) selected=0;
        }
    }
    void draw() const {
        int count=0;
        BeginScissorMode(0,66,724,472);
        auto pos=[&](Point p){auto q=cam.screen(p);return Vector2{float(q.x),float(q.y)};};
        for (auto& g:d.groups) if (d.visible(g)) {
            count+=int(g.lines.size());
            for (auto p:g.text) {
                auto q=pos(p);
                if (q.x>=0 && q.x<724 && q.y>=66 && q.y<538)
                    ui::text("T",int(q.x)-4,int(q.y)-8,14,ORANGE);
            }
            for (auto& line:g.lines) {
                auto u=pos(line.a),v=pos(line.b);
                if(line.width>0){
                    float w=float(std::max(1.,line.width*cam.scale));
                    DrawLineEx(u,v,w,color(line.rgb));
                    DrawCircleSector(u,w/2,0,360,16,color(line.rgb));
                    DrawCircleSector(v,w/2,0,360,16,color(line.rgb));
                    continue;
                }
                if ((u.x<0 && v.x<0)||(u.x>724 && v.x>724)||(u.y<66 && v.y<66)||(u.y>538 && v.y>538)) continue;
                DrawLineV(u,v,color(line.rgb));
            }
        }
        if (measure && selected) {
            DrawLineEx(pos(a),pos(b),2,ORANGE);
            DrawCircleV(pos(a),4,ORANGE); DrawCircleV(pos(b),4,ORANGE);
        }
        if (snapped) DrawCircleLinesV(pos(cursor),7,ui::accent);
        EndScissorMode();
        DrawRectangle(0,0,724,66,ui::panel);
        DrawRectangle(724,0,236,600,ui::panel);
        ui::text(TextFormat(plotMode?(holes?drillTitle:plotTitle):pcbMode?pcbTitle:title,unit(d.units),count),14,8,18,ui::accent);
        auto bounds=d.bounds();
        if(pcbMode)std::swap(bounds.low.y,bounds.high.y);
        double sign=pcbMode?-1:1;
        ui::text(bounds.empty?none:TextFormat(extent,bounds.low.x,bounds.high.x,sign*bounds.low.y,sign*bounds.high.y),14,37,16,LIGHTGRAY,696);
        ui::text(layerTitle,740,12,18,ui::accent);
        for (int i=0;i<17 && scroll+i<int(d.layers.size());++i) {
            auto& layer=d.layers[scroll+i];
            int y=48+i*28;
            if (layer.visible) DrawRectangle(742,y+6,13,13,color(layer.rgb));
            else DrawRectangleLines(742,y+6,13,13,GRAY);
            ui::text(layer.name,766,y+3,16,layer.visible?RAYWHITE:GRAY,186);
        }
        ui::text(helpLayers,740,538,16,LIGHTGRAY);
        ui::text(TextFormat("%i - %i / %i",scroll+1,std::min(scroll+17,int(d.layers.size())),int(d.layers.size())),740,568,16,LIGHTGRAY);
        if (measure && selected) ui::text(TextFormat(dist,distance(a,b),unit(d.units),b.x-a.x,sign*(b.y-a.y)),14,544,16,ORANGE);
        else if(plotMode) ui::text(plotInfo,14,544,16,ORANGE);
        else if(pcbMode) ui::text(TextFormat(pcbIssues,d.skipped),14,544,16,ORANGE);
        else if (d.skipped || d.paper) ui::text(TextFormat(issues,d.skipped,d.paper),14,544,16,ORANGE);
        else if (*unit(d.units)=='?') ui::text(unknown,14,544,16,ORANGE);
        else if (d.simplified) ui::text(style,14,544,16,ORANGE);
        else if (d.approximate) ui::text(approx,14,544,16,ORANGE);
        ui::text(measure?guide:help,14,572,16,LIGHTGRAY);
        if (details) {
            DrawRectangle(44,90,632,416,ui::panel);
            ui::text(plotMode?plotNote:pcbMode?pcbNotice:notice,60,106,17,LIGHTGRAY);
            ui::text(TextFormat(detail,page+1,std::max(1,(int(d.warnings.size())+9)/10)),60,138,17,ui::accent);
            for (int i=0;i<10 && page*10+i<int(d.warnings.size());++i)
                ui::text(d.warnings[page*10+i],60,171+i*25,16,RAYWHITE,585);
            if (d.simplified) ui::text(style,265,424,15,ORANGE);
            if (d.skipped>128) ui::text(limited,60,424,16,ORANGE);
            if (d.approximate) ui::text(approx,60,449,16,ORANGE);
            if (*unit(d.units)=='?') ui::text(unknown,60,474,16,ORANGE);
        }
    }
};
}
