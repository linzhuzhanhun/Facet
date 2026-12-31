#pragma once
#include "../commands.h"
#include "path.h"
#include "../ui.h"
#include <filesystem>
#include <fstream>
#include <rlgl.h>

namespace gcode {
inline Path load(const std::string& file) {
    auto path=std::filesystem::u8path(file);
    if (!std::filesystem::is_regular_file(path) || std::filesystem::file_size(path)>128*1024*1024)
        throw std::runtime_error("size");
    std::ifstream in(path,std::ios::binary);
    return parse(in);
}
inline const char *fail=zh::add("刀路读取失败，请检查有效移动、行长和文件大小"),
    *locate=zh::add("上下选择    回车定位前一段终点    白点为参考"),
    *title=zh::add("只读刀路    E 挤出 %s %i    T 空移 %s %i"),
    *range=zh::add("估算层 %i - %i / %i    末层 Z %.5g mm"),
    *height=zh::add("层高差 %.5g mm"), *unknown=zh::add("层高差未知"),
    *none=zh::add("未检测到挤出层"), *empty=zh::add("当前筛选无可见线段"),
    *bounds=zh::add("可见边界 mm    X %.6g ~ %.6g    Y %.6g ~ %.6g    Z %.6g ~ %.6g"),
    *warning=zh::add("I 查看跳过的 %i 行，预览可能不完整"),
    *list=zh::add("跳过记录 %i / %i    PgUp PgDn 翻页"),
    *cap=zh::add("仅列出前 4096 条"), *row=zh::add("第 %i 行    %s"),
    *hint=zh::add("[ ] 单层    Shift + [ ] 调整末层    Home 首层    A 全部    F 聚焦"),
    *on=zh::add("开"),*off=zh::add("关");
inline const char* reasons[]={
    zh::add("参数缺失或数值无效"),zh::add("参数重复"),zh::add("坐标超限"),
    zh::add("不支持此指令"),zh::add("不支持此参数"),
    zh::add("圆心或半径无效"),zh::add("仅支持 XY 平面和相对圆心")
};
struct Preview {
    Selection s;
    Summary stats;
    int selected=0,anchor=-1;
    bool details=false;
    RenderTexture2D cache{};
    Camera3D previous{};
    bool dirty=true;
    Preview()=default;
    Preview(const Preview&)=delete;
    Preview& operator=(const Preview&)=delete;
    ~Preview() { release(); }
    void release() {
        if (cache.id && IsWindowReady()) UnloadRenderTexture(cache);
        cache={};
        dirty=true;
    }
    void reset(const Path& p) {
        release();
        selected=0;
        anchor=-1;
        details=false;
        s={};
        s.all(p);
        stats.update(p,s);
    }
    void poll(const Path& p) {
        auto pressed=[](int k){return IsKeyPressed(k) || IsKeyPressedRepeat(k);};
        bool shift=IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT);
        if (actions::pressed(actions::issues)) { details=!details; dirty=true; }
        if (details && !p.issues.empty()) {
            int delta=pressed(KEY_UP)?-1:pressed(KEY_DOWN)?1:pressed(KEY_PAGE_UP)?-10:pressed(KEY_PAGE_DOWN)?10:0;
            if (delta) {
                dirty=true;
                selected=std::clamp(selected+delta,0,int(p.issues.size())-1);
                anchor=-1;
            }
            if (IsKeyPressed(KEY_ENTER)) {
                dirty=true;
                anchor=std::max(0,p.issues[selected].next-1);
                s.first=s.last=p.layerAt(anchor);
                s.deposit=s.travel=true;
                stats.update(p,s);
                return;
            }
        }
        if (actions::pressed(actions::travel)) s.travel=!s.travel;
        else if (actions::pressed(actions::deposit)) s.deposit=!s.deposit;
        else if (actions::formatKey(KEY_A)) s.all(p);
        else if (actions::formatKey(KEY_HOME)) s.first=s.last=0;
        else if (pressed(KEY_LEFT_BRACKET)) s.step(p,-1,shift);
        else if (pressed(KEY_RIGHT_BRACKET)) s.step(p,1,shift);
        else return;
        dirty=true;
        anchor=-1;
        stats.update(p,s);
    }
    void geometry(const Path& p,const Controls& ctl) const {
        auto a=stats.low,b=stats.high;
        double scale=std::max({b.x-a.x,b.y-a.y,b.z-a.z,1e-8});
        auto world=[&](Point v){
            return Vector3{float((v.x-(a.x+b.x)/2)/scale),float((v.z-(a.z+b.z)/2)/scale),
                           float(((a.y+b.y)/2-v.y)/scale)};
        };
        BeginMode3D(ctl.camera());
        auto batch=[&](const Index& index,Range r,Color color) {
            for (int base=r.first;base<r.end;base+=2048) {
                int end=std::min(base+2048,r.end);
                rlCheckRenderBatchLimit(2*(end-base));
                rlBegin(RL_LINES);
                rlColor4ub(color.r,color.g,color.b,255);
                for (int i=base;i<end;++i) {
                    int id=index.ids[i];
                    auto u=world(p.from(id)),v=world(p.moves[id].to);
                    rlVertex3f(u.x,u.y,u.z);
                    rlVertex3f(v.x,v.y,v.z);
                }
                rlEnd();
            }
        };
        batch(p.extrusion,stats.orange,ORANGE);
        batch(p.travel,stats.blue,SKYBLUE);
        if (details && anchor>=0) {
            auto pos=p.issues[selected].next?p.moves[anchor].to:Point{};
            DrawSphere(world(pos),ctl.radius*.005f,WHITE);
        }
        EndMode3D();
    }
    void draw(const Path& p,const Controls& ctl) {
        // Keep HUD text at native resolution. Only large static views reuse pixels.
        if (stats.extrusions+stats.travels>=100000 && !cache.id)
            cache=LoadRenderTexture(GetScreenWidth(),GetScreenHeight());
        if (stats.extrusions+stats.travels>=100000 && IsRenderTextureValid(cache)) {
            auto cam=ctl.camera();
            auto changed=[](Vector3 u,Vector3 v){return u.x!=v.x || u.y!=v.y || u.z!=v.z;};
            if (dirty || changed(cam.target,previous.target) || changed(cam.position,previous.position)) {
                BeginTextureMode(cache);
                ClearBackground(ui::background);
                geometry(p,ctl);
                EndTextureMode();
                previous=cam;
                dirty=false;
            }
            DrawTextureRec(cache.texture,{0,0,float(cache.texture.width),-float(cache.texture.height)},{0,0},WHITE);
        } else geometry(p,ctl);
        auto a=stats.low,b=stats.high;
        DrawRectangle(0,0,960,88,ui::panel);
        ui::text(TextFormat(title,s.deposit?on:off,stats.extrusions,s.travel?on:off,stats.travels),18,10,19,ui::accent);
        if (p.layers.empty()) ui::text(none,18,37,18,LIGHTGRAY);
        else {
            auto layer=p.layers[s.last];
            ui::text(TextFormat(range,s.first+1,s.last+1,int(p.layers.size()),layer.z),18,37,18,RAYWHITE);
            bool valid=s.last && layer.planar && p.layers[s.last-1].planar && layer.z>p.layers[s.last-1].z;
            ui::text(valid?TextFormat(height,layer.z-p.layers[s.last-1].z):unknown,530,37,18,LIGHTGRAY);
        }
        ui::text(stats.travels+stats.extrusions?TextFormat(bounds,a.x,b.x,a.y,b.y,a.z,b.z):empty,18,62,16,LIGHTGRAY);
        if (!p.issues.empty()) {
            int total=p.unsupported+p.malformed,n=int(p.issues.size());
            ui::text(TextFormat(warning,total),525,11,17,ORANGE);
            if (details) {
                int page=selected/10;
                int rows=std::min(10,n-page*10);
                DrawRectangle(540,96,410,78+25*rows+(total>n?24:0),ui::panel);
                ui::text(TextFormat(list,page+1,(n+9)/10),554,108,17,ui::accent);
                for (int i=0;i<10 && page*10+i<n;++i) {
                    auto issue=p.issues[page*10+i];
                    ui::text(TextFormat(row,issue.line,reasons[int(issue.reason)]),554,138+i*25,16,page*10+i==selected?ORANGE:RAYWHITE);
                }
                ui::text(locate,554,140+25*rows,15,LIGHTGRAY);
                if (total>n) ui::text(cap,554,164+25*rows,16,ORANGE);
            }
        }
        ui::text(hint,18,544,16,RAYWHITE);
        ui::text(zh::guide,18,570,16,LIGHTGRAY);
        DrawRectangle(690,568,14,3,ORANGE);
        ui::text("E",712,561,16,ORANGE);
        DrawRectangle(760,568,14,3,SKYBLUE);
        ui::text("T",782,561,16,SKYBLUE);
    }
};
}
