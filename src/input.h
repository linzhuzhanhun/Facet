#pragma once
#include "commands.h"
#include "reference_mode.h"
#include "length_units.h"
#include <raymath.h>
#include <algorithm>
#include <cmath>
#include <string>

enum class Command { Focus, Orbit, Pan, Zoom, Inspect, Human, White, Wire, Both, Maps, Vertex, Normals, Light, Channel, Select, UV, Face };
namespace actions {
struct Tool { Command cmd; Binding key; };
inline constexpr Tool tools[]={
 {Command::Focus,{Group::View,KEY_F,"聚焦 F"}},
 {Command::Human,{Group::View,KEY_F7,"人形 F7"}},
 {Command::White,{Group::View,KEY_W,"白模 W"}},
 {Command::Wire,{Group::View,KEY_Z,"线框 Z"}},
 {Command::Both,{Group::View,KEY_B,"双面 B"}},
 {Command::Inspect,{Group::Inspect,KEY_I,"检查 I"}},
 {Command::UV,{Group::Inspect,KEY_U,"UV  U"}},
 {Command::Maps,{Group::Material,KEY_T,"贴图 T"}},
 {Command::Vertex,{Group::Material,KEY_V,"顶点色 V"}},
 {Command::Normals,{Group::Inspect,KEY_N,"面法线 N"}}
};
inline constexpr Binding binding(Command cmd,bool fbx){
    if(fbx&&cmd==Command::Normals)return {Group::Inspect,KEY_N,"面法线 Shift+N",Shift};
    for(auto tool:tools)if(tool.cmd==cmd)return tool.key;
    return {Group::View,KEY_NULL,""};
}
// Fail the build on duplicate keys within each migrated context.
template<class... Entries> constexpr bool unique(Entries... entries){
    const Binding list[]={entries...};
    for(unsigned i=0;i<sizeof...(entries);i++)for(unsigned j=0;j<i;j++)
        if(list[i].key==list[j].key&&list[i].modifiers==list[j].modifiers)return false;
    return true;
}
constexpr bool modelKeys(bool fbx){
    for(auto t:tools){
        auto key=binding(t.cmd,fbx);
        for(auto other:tools)
            if(t.cmd!=other.cmd&&!unique(key,binding(other.cmd,fbx)))return false;
        if(!unique(key,openFile,guide,grid,spacing,stats,extents,help,layout,measure,corners,play,rest,rig,material))return false;
        if(fbx&&!unique(key,menu,thumbWhite,thumbMaterial,thumbVertex,guide,stats,help,layout,save,load,exportCopy,move,rotate,scale,panel,undo,
                         measure,corners,play,rest,rig,material))return false;
    }
    return true;
}
static_assert(modelKeys(true)&&modelKeys(false)&&unique(guide,help,histogram)&&unique(guide,help,travel,deposit,issues));
}
struct Controls {
    float yaw=.62f, pitch=.32f, radius=2.65f;
    Vector3 target{};
    lengths::Units units;
    Reference human=Reference::World;
    bool grid=true,statistics=true,extents=false;
    int spacing=0;
    bool calibrated=true;
    bool inspect=false, white=false, wire=false, both=false;
    bool uv=false,maps=false,vertex=false,normals=false;
    int face=0,selected=0,texChannel=0,vertexChannel=0;
    float light=.65f;
    Vector3 direction() const {
        return {sinf(yaw)*cosf(pitch),sinf(pitch),cosf(yaw)*cosf(pitch)};
    }
    Camera3D camera() const {
        return {Vector3Add(target,Vector3Scale(direction(),radius)),target,{0,1,0},42,CAMERA_PERSPECTIVE};
    }
    void execute(Command cmd, Vector2 d={}) {
        switch(cmd) {
        case Command::Focus: target={}; radius=2.65f; break;
        case Command::Orbit:
            yaw-=d.x*.008f;
            pitch=std::clamp(pitch+d.y*.008f,-1.53f,1.53f);
            break;
        case Command::Pan: {
            Vector3 right{cosf(yaw),0,-sinf(yaw)};
            auto up=Vector3CrossProduct(direction(),right);
            float scale=2*radius*tanf(21*DEG2RAD)/600;
            target=Vector3Add(target,Vector3Scale(Vector3Subtract(
                Vector3Scale(up,d.y),Vector3Scale(right,d.x)),scale));
            break;
        }
        case Command::Zoom: radius=std::clamp(radius*powf(.82f,d.y),.06f,40.f); break;
        case Command::Inspect: inspect=!inspect; uv=maps=false; break;
        case Command::Maps: maps=!maps; uv=inspect=false; break;
        case Command::UV: uv=!uv; maps=inspect=false; break;
        case Command::Face: face=int(d.x); break;
        case Command::Vertex: vertex=!vertex; if (vertex) white=false; break;
        case Command::Normals: normals=!normals; break;
        case Command::Light: light+=d.x; break;
        case Command::Channel:
            if (maps) texChannel=int(d.x);
            else { vertexChannel=int(d.x); vertex=true; white=false; }
            break;
        case Command::Select: selected=int(d.x); break;
        case Command::Human: human=human==Reference::Off?Reference::Beside:
            human==Reference::Beside?Reference::World:Reference::Off;
            break;
        case Command::White: white=!white; if (white) vertex=false; break;
        case Command::Wire: wire=!wire; break;
        case Command::Both: both=!both; break;
        }
    }
    void poll(bool fbx=false,bool allowHuman=true,bool navigationOnly=false) {
        if (IsMouseButtonDown(MOUSE_BUTTON_MIDDLE))
            execute(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT)?
                    Command::Pan:Command::Orbit,GetMouseDelta());
        auto wheel=GetMouseWheelMove();
        if (wheel) execute(Command::Zoom,{0,wheel});
        if(navigationOnly){if(actions::pressed(actions::binding(Command::Focus,false))||IsKeyPressed(KEY_KP_DECIMAL))execute(Command::Focus);return;}
        for (int n=0;n<5;++n) if (IsKeyPressed(KEY_ZERO+n)) execute(Command::Channel,{float(n),0});
        float move=(IsKeyDown(KEY_RIGHT)?1.f:0.f)-(IsKeyDown(KEY_LEFT)?1.f:0.f);
        if (move) execute(Command::Light,{move*GetFrameTime()*2,0});
        if(IsKeyPressed(KEY_KP_DECIMAL))execute(Command::Focus);
        for(auto tool:actions::tools){
            if(tool.cmd==Command::Human&&!allowHuman)continue;
            if(actions::pressed(actions::binding(tool.cmd,fbx)))execute(tool.cmd);
        }
    }
};
inline std::string droppedFile() {
    std::string path;
    if (IsFileDropped()) {
        auto files=LoadDroppedFiles();
        if (files.count) path=files.paths[0];
        UnloadDroppedFiles(files);
    }
    return path;
}
