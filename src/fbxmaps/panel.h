#pragma once
#include "../commands.h"
#include "binding.h"
#include "../ui.h"
#include "../view.h"
namespace fbxmaps {
inline const char *help=zh::add("M 材质 / 法线图 / AO / 粗糙度 / 金属度    逗号 RGB / R / G / B"),
    *names[]={"",zh::add("法线图"),"AO",zh::add("粗糙度"),zh::add("金属度")},
    *summary=zh::add("%s 原图 %s    三角面  已显示 %i   未绑定 %i   缺图或解码失败 %i   不支持 %i"),
    *keys=zh::add("M 下一贴图    逗号换通道    灰色为未显示    U 返回基础 UV"),
    *failed=zh::add("贴图检查超限或着色器不可用，返回材质");
struct Panel {
    Role role=Material;
    Layer layer;
    Shader shader{};
    int channel=0,missing=0;
    double until=0;
    Panel()=default;
    Panel(const Panel&)=delete;
    ~Panel(){if(shader.id)UnloadShader(shader);}
    void poll(const Scene& s,Controls& c,const maps::Bank& bank,bool enabled) {
        if(c.vertex || c.white || c.uv)role=Material;
        if(!enabled)return;
        if(actions::pressed(actions::material) && !s.textures.empty()) {
            role=Role((role+1)%Count);
            channel=missing=0;until=0;
            if(role==Material)return;
            try {
                Layer next;
                next.resolve(s,role);
                layer=std::move(next);
                for(int slot:layer.slots)if(slot>=0 && !bank.items.at(slot).texture.id)++missing;
                if(!shader.id) {
                    shader=LoadShaderFromMemory(nullptr,R"glsl(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
uniform int component;
out vec4 finalColor;
void main() {
    vec3 rgb=texture(texture0,fragTexCoord).rgb;
    if(component>0)rgb=vec3(rgb[component-1]);
    finalColor=vec4(rgb*fragColor.rgb,1.0);
}
)glsl");
                    if(shader.id==rlGetShaderIdDefault())shader={};
                    if(!shader.id)throw std::runtime_error("shader");
                }
                c.white=c.vertex=c.uv=c.maps=false;
            }catch(const std::exception&){role=Material;until=GetTime()+4;return;}
        }
        if(role!=Material && (actions::pressed(actions::material) || IsKeyPressed(KEY_COMMA))) {
            if(IsKeyPressed(KEY_COMMA))channel=(channel+1)%4;
            SetShaderValue(shader,GetShaderLocation(shader,"component"),&channel,SHADER_UNIFORM_INT);
        }
    }
    void draw(const Scene& s,const Controls& c,const maps::Bank& bank,const View& view)const {
        static const std::vector<Point> none;
        SurfacePreview preview{none,&layer.slots,nullptr,false,&layer.uv,shader};
        view.draw(s,c,bank,false,role==Material?nullptr:&preview);
    }
    void note()const {
        if(GetTime()<until)ui::text(failed,16,220,16,ORANGE);
        if(role==Material)return;
        const char* channels[]={"RGB","R","G","B"};
        int shown=int(layer.slots.size())-missing-layer.unsupported-layer.unbound;
        DrawRectangle(10,214,640,53,ui::panel);
        ui::text(TextFormat(summary,names[role],channels[channel],shown,layer.unbound,missing,layer.unsupported),
                 16,217,15,shown?ui::accent:ORANGE,630);
        ui::text(keys,16,241,15,LIGHTGRAY);
    }
};
}
