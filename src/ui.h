#pragma once
#include "input.h"
#include "maps.h"
#include "labels.h"
#include "measure.h"
#include <cstdio>
namespace ui {
constexpr Color background{49,54,62,255}, accent{132,225,206,255}, panel{29,34,41,245};
struct Block { int x,y; bool visible; void (*draw)(const Scene&,int,int); };
inline void geometry(const Scene& s,int x,int y) {
    text(zh::mesh,x,y,20,accent);
    text(TextFormat(zh::stats,int(s.vertices),int(s.edges),int(s.faces),int(s.triangles),int(s.instances)),x,y+28,18,RAYWHITE);
}
inline void metadata(const Scene& s,int x,int y) {
    text(zh::data,x,y,20,accent);
    text(TextFormat(zh::meta,int(s.materials),int(s.textures.size()),int(s.uvSets),int(s.colorSets),int(s.bones),int(s.clips)),x,y+28,18,RAYWHITE);
}
inline void rig(const Scene& s,int x,int y) {
    text(zh::rig,x,y,20,accent);
    if (s.hierarchy.empty() && s.actions.empty() && !s.skins) {
        text(zh::emptyRig,x,y+30,18,LIGHTGRAY);
        return;
    }
    text(TextFormat(zh::skin,int(s.skins),int(s.clusters),int(s.weights)),x,y+28,18,RAYWHITE,252);
    text(TextFormat(zh::keys,int(s.keys)),x,y+52,18,RAYWHITE);
    for (size_t i=0;i<std::min<size_t>(2,s.hierarchy.size());++i)
        text(TextFormat(zh::hierarchy,s.hierarchy[i].c_str()),x,y+76+int(i)*24,18,LIGHTGRAY,252);
    if (!s.actions.empty()) text(TextFormat(zh::clip,s.actions[0].name.c_str(),s.actions[0].seconds),x,y+128,18,accent,252);
}
inline void uvPanel(const Scene& s,Controls& ctl) {
    DrawRectangle(654,62,296,364,panel);
    int count=int(s.uvFaces.size());
    if (!count) {text(zh::noUV,674,80,18,LIGHTGRAY);return;}
    int d=IsKeyPressed(KEY_RIGHT_BRACKET)-IsKeyPressed(KEY_LEFT_BRACKET);
    if (d) ctl.execute(Command::Face,{float((ctl.face+count+d)%count),0});
    auto id=s.uvFaces.at(ctl.face);
    text(TextFormat(zh::uvTitle,int(id)),674,78,19,accent);
    DrawRectangle(674,114,256,256,background);
    BeginScissorMode(674,114,256,256);
    for (int i=1;i<8;++i) {
        DrawLine(674+i*32,114,674+i*32,370,panel);
        DrawLine(674,114+i*32,930,114+i*32,panel);
    }
    auto coord=[&](size_t i) {
        const auto& a=s.attributes[i];
        return Vector2{674+256*a.u,114+256*a.v};
    };
    for (int pass=0;pass<2;++pass) for (size_t i=0;i<s.surfaces.size();++i) {
        auto& face=s.surfaces[i];
        if (!face.uv || (face.faceId==id)!=bool(pass)) continue;
        for (size_t j=0;j<3;++j)
            DrawLineEx(coord(i*3+j),coord(i*3+(j+1)%3),pass?4.f:2.f,pass?ORANGE:accent);
    }
    EndScissorMode();
    text(zh::uvNote,674,386,17,LIGHTGRAY);
}
inline void channels(Controls& ctl,int x,int y) {
    const char* labels[]={"RGBA","R","G","B","A"};
    for (int i=0;i<5;++i) {
        Rectangle r{float(x+i*52),float(y),48,28};
        bool on=(ctl.maps?ctl.texChannel:ctl.vertexChannel)==i;
        DrawRectangleRec(r,on?accent:background);
        text(labels[i],int(r.x)+(48-length(labels[i],14))/2,y+7,14,on?panel:RAYWHITE);
        if (CheckCollisionPointRec(GetMousePosition(),r) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            ctl.execute(Command::Channel,{float(i),0});
    }
}
inline void textures(const Scene& s,Controls& ctl,maps::Bank& bank) {
    int count=int(s.textures.size());
    DrawRectangle(8,54,944,452,{25,30,37,255});
    text(zh::texTitle,24,70,16,accent);
    if (!count) { text(zh::empty,24,110,16,LIGHTGRAY); return; }
    for (int step:{-1,1}) {
        Rectangle r{float(step==-1?391:429),63,30,28};
        DrawRectangleRec(r,background);
        text(step==-1?"<":">",int(r.x)+10,69,16,RAYWHITE);
        if (IsKeyPressed(step==-1?KEY_LEFT_BRACKET:KEY_RIGHT_BRACKET) ||
            (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(),r)))
            ctl.execute(Command::Select,{float((ctl.selected+step+count)%count),0});
    }
    int first=ctl.selected/8*8;
    text(TextFormat("%i / %i",ctl.selected+1,count),294,70,16,LIGHTGRAY);
    for (int i=first;i<std::min(count,first+8);++i) {
        int y=99+45*(i-first);
        Rectangle r{18,float(y),444,43};
        bool hover=CheckCollisionPointRec(GetMousePosition(),r);
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) ctl.execute(Command::Select,{float(i),0});
        if (ctl.selected==i || hover) DrawRectangleRec(r,background);
        if (ctl.selected==i) DrawRectangle(18,y,3,43,accent);
        auto& t=s.textures[i];
        auto& item=bank.items[i];
        auto leaf=t.path.substr(t.path.find_last_of("/\\")+1);
        text(leaf.empty()?zh::unnamed:leaf,30,y+2,18,RAYWHITE,278);
        if (t.unresolvedOpacity) text(zh::inspectOpacity,30,y+21,17,ORANGE,414);
        else text(zh::translate(t.role),30,y+21,17,LIGHTGRAY,414);
        auto state=zh::translate(item.state);
        text(state,451-length(state,17),y+4,17,item.texture.id?accent:ORANGE);
    }
    channels(ctl,24,468);
    auto& t=s.textures[ctl.selected];
    auto tex=bank.image(ctl.selected,ctl.texChannel);
    text(t.path,482,65,18,RAYWHITE,450);
    text(t.bindings.empty()?zh::noLink:zh::translate(t.bindings),482,450,16,accent,450);
    if (!tex.id) {
        text(zh::noPreview,656,240,18,LIGHTGRAY);
        return;
    }
    float w=float(tex.width),h=float(tex.height),scale=std::min(442/w,342/h);
    for (int y=0;y<19;++y) for (int x=0;x<25;++x)
        DrawRectangle(483+x*18,96+y*18,18,18,(x+y)%2?background:Color{69,74,82,255});
    DrawTexturePro(tex,{0,0,w,h},{708-w*scale/2,267-h*scale/2,w*scale,h*scale},{},0,WHITE);
    text(TextFormat(zh::legend,tex.width,tex.height),482,477,17,LIGHTGRAY);
}
inline const char* faceCount=zh::add("原面 %i   三角面 %i");
inline void overlay(const Scene& s,const Bounds& b,Controls& ctl,maps::Bank& bank,bool stats,bool hints=true) {
    if(stats){
        text(TextFormat(faceCount,int(s.faces),int(s.surfaces.size())),20,120,17,accent,295);
        text(TextFormat(zh::axis,s.up.c_str()),20,68,16,LIGHTGRAY);
        if (s.metersPerUnit)
            text(TextFormat("高度 %.6g %s",b.height()*ctl.units.scale(s.metersPerUnit),ctl.units.symbol()),20,94,18,RAYWHITE);
        else text(TextFormat("高度 %.6g %s (假定 %s)",b.height()*ctl.units.scale({}),ctl.units.symbol(),lengths::symbols[ctl.units.assumed]),20,94,18,RAYWHITE);
    }
    if (!ctl.maps) {
        int missing=0,other=0;
        bool inspectOnly=false,unavailable=false;
        for (size_t i=0;i<bank.items.size();++i) {
            auto& item=bank.items[i];
            if (s.textures[i].unresolvedOpacity) {
                inspectOnly=true;
                unavailable|=!item.texture.id;
            }
            if (item.state=="Missing") ++missing;
            else if (!item.texture.id) ++other;
        }
        if (inspectOnly) text(unavailable?zh::separateMissing:zh::separate,328,96,16,ORANGE,310);
        if (missing || other)
            text(TextFormat(zh::warning,missing,other),328,69,17,ORANGE);
    }
    if(hints){
    DrawRectangle(0,560,960,40,panel);
    text(zh::guide,20,570,18,LIGHTGRAY);
    text(zh::dropShort,764,570,18,accent);
    }
    if (ctl.maps && ctl.vertex && !s.colorSets) text(zh::noColors,18,476,16,ORANGE);
    if (ctl.vertex && !ctl.maps) {
        if (s.colorSets) channels(ctl,16,472);
        else text(zh::noColors,18,476,16,ORANGE);
    }
    if (ctl.maps) textures(s,ctl,bank);
    if (ctl.uv) uvPanel(s,ctl);
    if (!ctl.inspect) return;
    const Block blocks[]={{670,60,true,geometry},{670,194,true,metadata},{670,328,true,rig}};
    for (auto b:blocks) if (b.visible) {
        DrawRectangle(b.x,b.y,276,b.draw==rig?174:126,panel);
        b.draw(s,b.x+14,b.y+14);
    }
}
}
