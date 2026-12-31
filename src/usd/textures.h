#pragma once
#include "model.h"
#include "../ui.h"
#include <rlgl.h>

namespace usd {
inline const char *fileTitle=zh::add("包内文件与直连绑定    %i / %i    PgUp / PgDn 翻页    左右横移    R 关闭"),
    *browse=zh::add("上下或点击选项    0 原始 RGB    1 至 4 单通道灰度    M 单件表面"),
    *noImage=zh::add("根层文件，没有图像"),*unavailable=zh::add("未启用图像解码，仅有清单"),
    *missingAlpha=zh::add("无源 Alpha"),*withAlpha=zh::add("含源 Alpha"),
    *badUpload=zh::add("无法创建纹理"),*selectBinding=zh::add("选择下方绑定行检查表面"),
    *noLink=zh::add("不支持此坐标连接或动态参数"),
    *noWrap=zh::add("寻址未明确或不支持，仅查看原图"),
    *noSet=zh::add("UV 集无效或超出支持范围"),
    *unbound=zh::add("这些面未绑定材质"),
    *noTexture=zh::add("无可核实的直连贴图或不支持此材质"),
    *noShader=zh::add("寻址着色器不可用，仅查看原图"),
    *outOfRange=zh::add("当前帧无可用面或 UV 超限"),
    *ready=zh::add("M 单件表面    仅查看原始值"),
    *surfaceText=zh::add("绑定面原始通道 %s    M 返回    R 关闭    0 至 4 切换    不计算材质"),
    *values=zh::add("像素 %i, %i    RGB %i %i %i"),
    *sizeLabel=zh::add("%u × %u    %s    %s");

class Textures {
    int selected=1,scroll=0,mode=0;
    int uploaded=-1,uploadedMode=-1;
    Texture2D texture{};
    bool surface=false;
    static const char* name(int channel) {
        constexpr const char* labels[]={"RGB","R","G","B","A"};
        return labels[channel];
    }
    const Link* binding(const Session& s) const {
        int i=selected-1-int(s.images.size());
        return i>=0?&s.links.at(i):nullptr;
    }
    int index(const Session& s) const {
        auto link=binding(s);
        return link?int(link->image):selected-1;
    }
    const char* upload(const Session& s) {
        int id=index(s);
        if(id<0) return noImage;
        if(id==127) return binding(s)->reason==4?unbound:noTexture;
        auto& src=s.images[id];
        if(src.rgba.empty()) return unavailable;
        if(mode==4 && !src.alpha) return missingAlpha;
        if(uploaded==id && uploadedMode==mode) return texture.id?nullptr:badUpload;
        if(texture.id) UnloadTexture(texture);
        texture={};
        uploaded=id;uploadedMode=mode;
        try {
            auto pixels=src.channel(mode);
            Image img{pixels.data(),int(src.width),int(src.height),1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            texture=LoadTextureFromImage(img);
        } catch(const std::bad_alloc&) {return badUpload;}
        if(!texture.id) return badUpload;
        SetTextureFilter(texture,TEXTURE_FILTER_POINT);
        SetTextureWrap(texture,TEXTURE_WRAP_CLAMP);
        return nullptr;
    }
    Shader sampler{};
    int wrapLocation=-1;
    bool tried=false;
    bool initSampler() {
        if(tried) return wrapLocation>=0;
        tried=true;
        // Fold *after* interpolation. Wrapping a face's corners before
        // rasterization would interpolate across the wrong side of a seam.
        sampler=LoadShaderFromMemory(nullptr,R"GLSL(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform ivec2 addressing;
out vec4 finalColor;
float fold(float v,int mode) {
    if(mode==0) return fract(v);
    if(mode==2) return 1.0-abs(mod(v,2.0)-1.0);
    return clamp(v,0.0,1.0);
}
void main() {
    vec2 p=fragTexCoord;
    if((addressing.x==3 && (p.x<0.0 || p.x>1.0)) ||
       (addressing.y==3 && (p.y<0.0 || p.y>1.0))) {
        // A zero sample is displayed as opaque black, including in alpha mode.
        finalColor=vec4(0,0,0,1);
        return;
    }
    vec2 uv=vec2(fold(p.x,addressing.x),1.0-fold(p.y,addressing.y));
    finalColor=texture(texture0,uv);
}
)GLSL");
        if(sampler.id && sampler.id!=rlGetShaderIdDefault())
            wrapLocation=GetShaderLocation(sampler,"addressing");
        return wrapLocation>=0;
    }
    static auto mapped(const Model& m,const Range& r,const Link& link,unsigned j) {
        return link.transform(link.slot?r.alternate[j-r.firstCorner]:m.corners[j].st);
    }
    const Range* match(const Link* link,const Model& m) const {
        if(!link || link->reason || link->mesh.empty()) return nullptr;
        for(auto& r:m.ranges) if(m.paths[r.path]==link->mesh) {
            if(link->slot && r.alternate.empty()) return nullptr;
            bool found=false;
            for(size_t i=r.first;i<r.end;++i) if(r.group(i)==link->group) {
                found=true;
                for(auto j:m.mesh.triangles[i]) {
                    if(!link->slot && !(m.corners[j].flags&2)) return nullptr;
                    for(auto v:mapped(m,r,*link,j)) if(std::abs(v)>4096) return nullptr;
                }
            }
            return found?&r:nullptr;
        }
        return nullptr;
    }
    void model(const Controls& c,const Model& m,const Range& r,const Link& link) const {
        auto low=m.mesh.vertices[m.mesh.triangles[r.first][0]].p,high=low;
        for(size_t i=r.first;i<r.end;++i) for(auto j:m.mesh.triangles[i]) {
            auto& v=m.mesh.vertices[j].p;
            for(int k=0;k<3;++k) {low[k]=std::min(low[k],v[k]);high[k]=std::max(high[k],v[k]);}
        }
        double span=std::max({high[0]-low[0],high[1]-low[1],high[2]-low[2]});
        if(span<=0) return;
        int modes[2]={int(link.s),int(link.t)};
        BeginMode3D(c.camera());
        BeginShaderMode(sampler);
        SetShaderValue(sampler,wrapLocation,modes,SHADER_UNIFORM_IVEC2);
        rlDrawRenderBatchActive();
        rlDisableBackfaceCulling();
        for(size_t i=r.first;i<r.end;++i) {
            if(r.group(i)!=link.group) continue;
            rlSetTexture(texture.id);
            rlBegin(RL_QUADS);
            for(int k:{0,1,2,2}) {
                auto j=m.mesh.triangles[i][k];
                auto st=mapped(m,r,link,j);
                auto axis=[&](int l){return float((m.mesh.vertices[j].p[l]-(high[l]+low[l])*.5)/span);};
                rlColor4ub(255,255,255,255);
                rlTexCoord2f(float(st[0]),float(st[1]));
                rlVertex3f(axis(0),axis(1),axis(2));
            }
            rlEnd();
        }
        rlSetTexture(0);
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
        EndShaderMode();
        EndMode3D();
        ui::text(TextFormat(surfaceText,name(mode)),22,86,16,ui::accent);
    }
    void preview(const ImageData& src,const char* failure) const {
        if(src.width) ui::text(TextFormat(sizeLabel,src.width,src.height,src.alpha?withAlpha:missingAlpha,name(mode)),
                              552,128,17,ui::accent);
        if(failure) {ui::text(failure,552,245,16,ORANGE);return;}
        float scale=std::min(350.f/src.width,208.f/src.height);
        float w=scale*src.width,h=scale*src.height;
        Rectangle dst{731-w*.5f,264-h*.5f,w,h};
        DrawTexturePro(texture,{0,0,float(src.width),float(src.height)},dst,{0,0},0,WHITE);
        auto mouse=GetMousePosition();
        if(CheckCollisionPointRec(mouse,dst)) {
            int x=std::clamp(int((mouse.x-dst.x)/scale),0,int(src.width)-1);
            int y=std::clamp(int((mouse.y-dst.y)/scale),0,int(src.height)-1);
            auto p=src.rgba.data()+4*(y*src.width+x);
            std::string line=TextFormat(values,x,y,p[0],p[1],p[2]);
            if(src.alpha) line+=TextFormat("   A %i",p[3]);
            ui::text(line,550,375,15,RAYWHITE,368);
        }
    }
public:
    bool open=false;
    Textures()=default;
    Textures(const Textures&)=delete;
    ~Textures(){
        if(texture.id) UnloadTexture(texture);
        if(sampler.id && sampler.id!=rlGetShaderIdDefault()) UnloadShader(sampler);
    }
    int row() const {return selected;}
    int linkIndex(const Session& s) const {return selected-1-int(s.images.size());}
    void locate(const Session& s,int i) {
        selected=i<0?0:1+int(s.images.size())+i;
        mode=i<0?0:int(s.links[i].channel);
        scroll=0;
        surface=false;
    }
    void close(){open=false;surface=false;}
    void draw(const Session& s,const Model& m,const Controls& c) {
        int count=int(s.package.size());
        if(!surface) {
            int row=selected+IsKeyPressed(KEY_DOWN)-IsKeyPressed(KEY_UP)
                    +12*(IsKeyPressed(KEY_PAGE_DOWN)-IsKeyPressed(KEY_PAGE_UP));
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && GetMouseX()>=46 && GetMouseX()<536 &&
               GetMouseY()>=124 && GetMouseY()<424) {
                int hit=selected/12*12+(GetMouseY()-124)/25;
                if(hit<count) row=hit;
            }
            row=std::clamp(row,0,count-1);
            if(row!=selected) {
                selected=row;
                auto link=binding(s);
                mode=link?int(link->channel):0;
                scroll=0;
            }
        }
        for(int i=0;i<5;++i) if(IsKeyPressed(KEY_ZERO+i)) mode=i;
        auto error=upload(s);
        auto link=binding(s);
        auto range=match(link,m);
        const char* status=!link?selectBinding:link->reason==1?noLink:link->reason==2?noWrap:
                           link->reason==3?noSet:!range?outOfRange:ready;
        if(range && !error && !initSampler()) {range=nullptr;status=noShader;}
        if(error || !range) surface=false;
        else if(IsKeyPressed(KEY_M)) surface=!surface;
        if(surface) {
            model(c,m,*range,*link);
            ui::text(s.package[selected],22,113,16,RAYWHITE,900);
            return;
        }
        int first=selected/12*12,end=std::min(first+12,count),limit=0;
        for(int i=first;i<end;++i) limit=std::max(limit,ui::length(s.package[i],16)-465);
        scroll=std::clamp(scroll+12*(int(IsKeyDown(KEY_RIGHT))-int(IsKeyDown(KEY_LEFT))),0,limit);
        DrawRectangle(34,83,892,396,{29,34,41,255});
        ui::text(TextFormat(fileTitle,first/12+1,(count+11)/12),54,94,17,ui::accent);
        BeginScissorMode(46,124,490,300);
        for(int i=first;i<end;++i) {
            if(i==selected) DrawRectangle(46,124+(i-first)*25,490,25,{61,72,84,255});
            ui::text(s.package[i],54-scroll,126+(i-first)*25,16,i==selected?ORANGE:i?RAYWHITE:GRAY);
        }
        EndScissorMode();
        if(selected && index(s)!=127) preview(s.images[index(s)],error);
        else ui::text(error,552,246,16,LIGHTGRAY);
        if(!error) ui::text(status,
                            552,405,15,range?ui::accent:LIGHTGRAY);
        ui::text(browse,54,441,16,LIGHTGRAY);
    }
};
}
