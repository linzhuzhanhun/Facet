#pragma once
#include <raylib.h>
#include "length_units.h"

// A shortcut belongs to an owner. Only that owner decides availability and
// executes the action. In particular, model T and toolpath T never compete.
namespace actions {
enum class Group { File, View, Inspect, Material, Motion, Transform, Format, Settings };
enum Modifier { Plain=0, Shift=1, Ctrl=2 };
struct Binding {
    Group group;
    int key;
    const char* label;
    int modifiers=Plain;
    bool matches(int mods) const {return mods==modifiers;}
};
inline int modifiers(){
    if(IsKeyDown(KEY_LEFT_ALT)||IsKeyDown(KEY_RIGHT_ALT)||
       IsKeyDown(KEY_LEFT_SUPER)||IsKeyDown(KEY_RIGHT_SUPER))return -1;
    return (IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT)?Shift:0) |
           (IsKeyDown(KEY_LEFT_CONTROL)||IsKeyDown(KEY_RIGHT_CONTROL)?Ctrl:0);
}
// One viewer and one UI thread. Menu selections live for one input pass
// and never modify raylib's keyboard state.
inline Binding selected{};
#ifdef _WIN32
// Menu only. Never pass this sentinel to raylib's keyboard array.
inline constexpr Binding shellSettings{Group::Settings,-1,"资源管理器缩略图设置"};
#endif
inline Binding unitChoice(int i,bool assumed){
    return {Group::Settings,(assumed?-20:-10)-i,lengths::names[i]};
}
inline bool requested(Binding b){
    return selected.key&&b.group==selected.group&&b.key==selected.key&&b.modifiers==selected.modifiers;
}
inline bool pressed(Binding b){
    return selected.key?requested(b):b.key>0&&IsKeyPressed(b.key)&&b.matches(modifiers());
}
// Dedicated format views own the active list. Never simulate keyboard input.
inline bool formatKey(int key){
    return selected.key?requested({Group::Format,key,""}):IsKeyPressed(key);
}
inline constexpr Rectangle formatTab{8,476,106,32};
inline constexpr Rectangle quickHelp{118,476,62,32};
inline bool quickVisible=false;
inline bool canvasClick(){
    auto p=GetMousePosition();
    return IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&!CheckCollisionPointRec(p,formatTab)&&
        !(quickVisible&&(CheckCollisionPointRec(p,quickHelp)));
}
inline constexpr Binding
 openFile{Group::File,KEY_O,"打开文件 Ctrl+O",Ctrl},
 menu{Group::Settings,KEY_F10,"菜单 F10"},
 thumbWhite{Group::File,KEY_F8,"白模缩略图 F8"},
 thumbMaterial{Group::File,KEY_F9,"材质缩略图 F9"},
 thumbVertex{Group::File,KEY_F9,"顶点色缩略图 Ctrl+F9",Ctrl},
 guide{Group::Settings,KEY_F2,"使用引导 F2"}, extents{Group::View,KEY_F5,"整体尺寸 Shift+F5",Shift}, stats{Group::View,KEY_F5,"统计与尺寸 F5"},
 grid{Group::View,KEY_F3,"地面网格 F3"},
 spacing{Group::View,KEY_F3,"网格间距 Shift+F3",Shift},
 help{Group::Settings,KEY_H,"帮助 H"}, layout{Group::Settings,KEY_F6,"切换布局 F6"},
 histogram{Group::Format,KEY_F4,"F4 直方图"},
 measure{Group::Inspect,KEY_D,"测距 D"}, corners{Group::Inspect,KEY_Q,"角点法线 Q"},
 save{Group::File,KEY_S,"保存项目 Ctrl+S",Ctrl}, load{Group::File,KEY_L,"载入项目 Ctrl+L",Ctrl},
 exportCopy{Group::File,KEY_E,"另存 FBX Ctrl+E",Ctrl},
 move{Group::Transform,KEY_G,"移动 G"}, rotate{Group::Transform,KEY_R,"旋转 R"},
 scale{Group::Transform,KEY_S,"缩放 S"}, panel{Group::Transform,KEY_N,"变换栏 N"},
 undo{Group::Transform,KEY_Z,"撤销 Ctrl+Z",Ctrl},
 play{Group::Motion,KEY_SPACE,"播放 / 暂停"}, rest{Group::Motion,KEY_HOME,"返回静态"},
 rig{Group::Motion,KEY_J,"骨骼 J"}, material{Group::Material,KEY_M,"材质 M"},
 travel{Group::Format,KEY_T,"空移 T"}, deposit{Group::Format,KEY_E,"挤出 E"},
 issues{Group::Format,KEY_I,"跳过记录 I"};
}
