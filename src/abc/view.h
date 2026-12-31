#pragma once
#include "model.h"
#include "../ui.h"
#include <rlgl.h>
#include "../static3d/effects.h"
namespace abc {
inline const char* disabled=zh::add("此版本未启用 Alembic，请使用启用 Alembic 的版本");
#ifndef FACET_ALEMBIC
inline const char* message(const std::exception&) {return disabled;}
struct View {
    explicit View(const std::string&) {throw Error(Problem::Disabled);}
    Font font() const {return {};}
    void draw(const Controls&) {}
};
#else
inline const char* errors[]={disabled,zh::add("Alembic 读取失败，仅支持 Ogawa"),
    zh::add("Alembic 文件、采样或几何超限"),zh::add("无支持的几何，或包含实例或投影变换"),
    zh::add("仅支持无权重的线性曲线"),zh::add("面、点或曲线计数及索引无效"),
    zh::add("法线或 UV 数据无效"),zh::add("面退化、自交或不共面")};
inline const char* message(const std::exception& e) {
    auto p=dynamic_cast<const Error*>(&e);
    return errors[int(p?p->reason:Problem::Read)];
}
inline const char *info=zh::add("Alembic    网格 %u    顶点 %u    面 %u    三角面 %i    含法线 %u    含 UV %u"),
    *axis=zh::add("轴与单位未知    视口 +Y    其他节点 %u"),
    *fx=zh::add("P 粒子 %i  %s   -/+ %i px     C 线性曲线 %i  %s   控制点 %i"),
    *visible=zh::add("显示"),*hidden=zh::add("隐藏"),*empty=zh::add("当前采样无可显示几何"),
    *unsupported=zh::add("已跳过非线性或带权曲线节点 %u"),
    *timeText=zh::add("%s   采样 %i / %i     %.6g 秒     范围 %.6g ~ %.6g 秒"),
    *paused=zh::add("暂停"),*playing=zh::add("播放"),*still=zh::add("静态"),
    *help=zh::add("空格 播放或暂停    [ ] 逐采样    F 聚焦    Z 线框    U 首套 UV    N 法线色    I 层级"),
    *tree=zh::add("层级    PgUp / PgDn"),*failed=zh::add("采样失败，已保留上一帧    %s"),
    *uvHelp=zh::add("首套 UV    方框为 0 到 1"),*missing=zh::add("缺少法线的面以灰色显示");
inline Scene glyphs(const Archive& a) {Scene s;s.hierarchy=a.paths;return s;}
struct View {
    Archive archive;
    Frame frame;
    ui::Labels labels;
    size_t current=0;
    int page=0;
    bool play=false,showPoints=true,showCurves=true,framed=false;
    int pointSize=5;
    double clock=0,span=1;
    static3d::Vec center{};
    const char* failure=nullptr;
    explicit View(const std::string& path):archive(path),frame(archive.sample(0)),labels(glyphs(archive)) {
        if(!labels.font.texture.id) throw Error(Problem::Read);
        clock=archive.times.front();
        focus();
    }
    Font font() const {return labels.font;}
    void focus() {
        auto d=frame.bounds;
        if(d.empty) return;
        framed=true;
        span=0;
        for(int k=0;k<3;++k) {
            span=std::max(span,d.high[k]-d.low[k]);
            center[k]=(d.high[k]+d.low[k])*.5;
        }
        if(span==0) span=1;
    }
    void poll() {
        if(actions::formatKey(KEY_P)) showPoints=!showPoints;
        if(actions::formatKey(KEY_C)) showCurves=!showCurves;
        if(IsKeyPressed(KEY_EQUAL)||IsKeyPressed(KEY_KP_ADD)) pointSize=std::min(12,pointSize+1);
        if(IsKeyPressed(KEY_MINUS)||IsKeyPressed(KEY_KP_SUBTRACT)) pointSize=std::max(1,pointSize-1);
        auto& times=archive.times;
        size_t next=current;
        if(actions::formatKey(KEY_SPACE) && times.size()>1) {
            play=!play;
            clock=play && current+1==times.size()?times.front():times[current];
        }
        int step=IsKeyPressed(KEY_RIGHT_BRACKET)-IsKeyPressed(KEY_LEFT_BRACKET);
        if(step) {
            play=false;
            next=size_t(std::clamp(int(current)+step,0,int(times.size())-1));
            failure=nullptr;
        } else if(play) {
            clock+=GetFrameTime();
            if(clock>=times.back()) {clock=times.back();play=false;}
            next=size_t(std::upper_bound(times.begin(),times.end(),clock)-times.begin()-1);
        }
        if(next!=current) {
            try {
                frame=archive.sample(next);
                current=next;
                if(!framed) focus();
                failure=nullptr;
            } catch(const std::exception& e) {
                play=false;
                failure=message(e);
            }
        }
        if(actions::pressed(actions::binding(Command::Focus,false))||IsKeyPressed(KEY_KP_DECIMAL)) focus();
        int change=IsKeyPressed(KEY_PAGE_DOWN)-IsKeyPressed(KEY_PAGE_UP);
        page=std::clamp(page+change,0,(int(archive.paths.size())-1)/15);
    }
    Vector3 world(const static3d::Vec& v) const {
        return {float((v[0]-center[0])/span),float((v[1]-center[1])/span),float((v[2]-center[2])/span)};
    }
    void geometry(const Controls& c) const {
        BeginMode3D(c.camera());
        rlDisableBackfaceCulling();
        rlBegin(c.wire?RL_LINES:RL_TRIANGLES);
        for(auto tri:frame.mesh.triangles) {
            Vector3 p[3];
            for(int i=0;i<3;++i) p[i]=world(frame.mesh.vertices[tri[i]].p);
            auto face=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(p[1],p[0]),Vector3Subtract(p[2],p[0])));
            auto emit=[&](int i) {
                auto& a=frame.corners[tri[i]];
                auto n=a.hasNormal?Vector3{a.normal[0],a.normal[1],a.normal[2]}:face;
                float l=.35f+.65f*std::abs(Vector3DotProduct(n,{.36f,.8f,.46f}));
                if(c.normals && a.hasNormal) rlColor4ub(127*(1+n.x),127*(1+n.y),127*(1+n.z),255);
                else if(c.normals) rlColor4ub(150,150,150,255);
                else rlColor4ub(160*l,203*l,222*l,255);
                rlVertex3f(p[i].x,p[i].y,p[i].z);
            };
            for(int i=0;i<3;++i) {emit(i);if(c.wire) emit((i+1)%3);}
        }
        rlEnd();
        static3d::effects(c.camera(),frame,[this](const auto& v){return world(v);},
                          showPoints,showCurves,pointSize);
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
        EndMode3D();
    }
    void uv() const {
        float lo=0,hi=1;
        for(auto& a:frame.corners) if(a.hasUV)
            for(auto x:a.uv) {lo=std::min(lo,x);hi=std::max(hi,x);}
        auto point=[&](float x,float y) {
            double scale=380./(double(hi)-lo);
            return Vector2{float(290+(double(x)-lo)*scale),float(486-(double(y)-lo)*scale)};
        };
        auto a=point(0,1),b=point(1,0);
        DrawRectangleLinesEx({a.x,a.y,b.x-a.x,b.y-a.y},2,GRAY);
        rlBegin(RL_LINES);
        rlColor4ub(112,217,238,255);
        for(auto t:frame.mesh.triangles) if(frame.corners[t[0]].hasUV)
            for(int i:{0,1,1,2,2,0}) {
                auto u=frame.corners[t[i]].uv;
                auto q=point(u[0],u[1]);
                rlVertex2f(q.x,q.y);
            }
        rlEnd();
        ui::text(frame.uvs?uvHelp:zh::noUV,16,79,16,ui::accent);
    }
    void draw(const Controls& c) {
        poll();
        if(c.uv) uv(); else geometry(c);
        if(!c.uv && c.normals) ui::text(missing,16,79,16,LIGHTGRAY);
        if(c.inspect) {
            DrawRectangle(570,72,390,434,ui::panel);
            ui::text(tree,584,80,17,ui::accent);
            for(int i=0;i<15 && page*15+i<int(archive.paths.size());++i)
                ui::text(archive.paths[page*15+i],584,110+i*26,16,RAYWHITE,365);
        }
        DrawRectangle(0,0,960,70,ui::panel);
        DrawRectangle(0,510,960,90,ui::panel);
        ui::text(TextFormat(info,frame.meshes,frame.positions,frame.mesh.faces,int(frame.mesh.triangles.size()),
                            frame.normals,frame.uvs),16,9,19,ui::accent);
        ui::text(TextFormat(fx,int(frame.points.size()),showPoints?visible:hidden,pointSize,
                            int(frame.strands.size()),showCurves?visible:hidden,int(frame.controls.size())),
                 16,40,16,RAYWHITE,580);
        ui::text(TextFormat(axis,archive.skipped),610,40,15,archive.skipped?ORANGE:LIGHTGRAY,340);
        if(frame.bounds.empty && !c.uv) ui::text(empty,335,286,18,LIGHTGRAY);
        if(frame.unsupported) ui::text(TextFormat(unsupported,frame.unsupported),16,450,16,ORANGE);
        auto& t=archive.times;
        ui::text(TextFormat(timeText,t.size()==1?still:play?playing:paused,int(current+1),int(t.size()),
                            t[current],t.front(),t.back()),16,518,18,RAYWHITE);
        DrawRectangle(16,547,928,3,GRAY);
        DrawRectangle(16,547,t.size()==1?928:int(928*(t[current]-t.front())/(t.back()-t.front())),3,ui::accent);
        ui::text(help,16,562,17,LIGHTGRAY);
        if(failure) ui::text(TextFormat(failed,failure),16,480,17,ORANGE);
    }
};
#endif
}
