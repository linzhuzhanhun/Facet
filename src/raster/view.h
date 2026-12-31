#pragma once
#include "../ui.h"
#include "image.h"
#include "histogram_view.h"
#include "seam_view.h"
#include <rlgl.h>

namespace raster {
inline const char *errors[]={
    zh::add("图片读取失败"),zh::add("图片损坏、截断或格式与扩展名不符"),
    zh::add("图片超限，最多 72 MiB、单边 8192、总计 16777216 像素"),
    zh::add("不支持该编码，请使用 8 或 16 位 PNG、单扫描 JPEG 或常规 TGA / BMP"),
    zh::add("此构建未启用独立 PNG / JPEG 解码"),zh::add("无法创建贴图或通道着色器"),
    zh::add("不支持此 DDS 布局，仅支持二维或完整立方体及其数组，RGBA8、BGRA8、BC1 至 BC7"),
    zh::add("不支持该 KTX2 类型、格式或超压缩方式"),
    zh::add("KTX2 数据格式描述与像素格式不符或不支持"),
    zh::add("KTX2 方向、键值数据或通道重排不支持"),
    zh::add("此构建未启用 KTX2 Zstd 解压"),
    zh::add("此构建不支持未指定格式的 KTX2，Basis 转码未启用"),
    zh::add("Basis 转码失败、超时或隔离进程不可用"),
    zh::add("仅支持 Radiance RGBE 逐像素或标准扫描线 RLE，不支持 XYZE 和旧式重复编码"),
    zh::add("HDR 超限，单边 8192、总计 8388608 像素、头部 64 KiB、单行小于 4096 字节"),
    zh::add("此构建未启用 OpenEXR"),
    zh::add("EXR 损坏、超限或隔离读取失败"),
    zh::add("EXR 数据窗口和显示窗口必须一致，像素须为方形"),
    zh::add("EXR 暂不支持降采样通道"),
    zh::add("EXR 仅支持 RGB、RGBA 或单独 Y 通道，类型 HALF 或 FLOAT"),
    zh::add("EXR 仅支持单部件扫描线及无压缩、ZIP、ZIPS、RLE"),
    zh::add("16 位 PNG 超限，最多 8388608 像素")};
inline const char *pngInfo=zh::add("原值 / 归一化 · 8位预览"),
    *pngGuide=zh::add("16 位整数   统计和对边使用原值   无色彩管理   F 适配   空格 原大   0 RGB   1–4 单通道");
inline const char *exrGuide=zh::add("负 %u   NaN %u   +Inf %u   -Inf %u    紫 非有限    [ ] EV    T 映射    8 位预览"),
    *exrInfo=zh::add("原值  H=HALF  F=FLOAT"),*exrNone=zh::add("无有限值"),
    *exrAlpha=zh::add("A 预览裁切至 0–1"),*exrHover=zh::add("移至图片取样    文件窗口坐标");
inline const char *bc6Guide=zh::add("[ ] mip    PgUp/Dn 层    左右 面    -/= EV    T 映射    8 位预览    范围 %.4g ~ %.4g"),
    *bc6Info=zh::add("解码浮点  %+d EV  %s");
inline const char *hdrGuide=zh::add("滚轮 缩放    中键 平移    F 适配    空格 1:1    [ ] 曝光    T 映射    8 位 sRGB 预览"),
    *hdrClip=zh::add("裁切"),*hdrRange=zh::add("范围 %.4g ~ %.4g"),
    *hdrInfo=zh::add("RGB 浮点 · 未应用头部校正");
inline const char* message(const std::exception& e) {
    auto detail=dynamic_cast<const Failure*>(&e);
    return errors[detail?int(detail->reason):0];
}
inline const char *title=zh::add("%s    %u × %u    %u 位/像素    %s    %u 字节"),
    *basisTitle=zh::add("%s    %u × %u    有损转码    %s    %u 字节"),
    *lossy=zh::add("有损转码值 · 无色彩管理"),
    *ddsTitle=zh::add("%s    %u × %u    %u bpp    %s    %u 字节"),
    *oneBit=zh::add("BC1 可用 1 位透明"),
    *noBlue=zh::add("仅 R、G，无 B 和 A"),
    *redOnly=zh::add("仅 R，无 G、B 和 A"),
    *mipError=zh::add("切层失败，保留当前层"),
    *signedView=zh::add("预览 -1 到 1 映射为黑到白"),
    *surfaceGuide=zh::add("PgUp / PgDn 数组层    左右键 立方体面    [ ] mip    F 适配    空格 原大    * 色彩空间未声明"),
    *layerLabel=zh::add("层 %u/%u"),
    *ddsGuide=zh::add("[ ] 切换 mip    滚轮 缩放    中键 平移    F 适配    空格 原大    * 色彩空间未声明"),
    *rgValue=zh::add("像素 %i, %i    R %.5f"),
    *withAlpha=zh::add("含源 Alpha"),*without=zh::add("无源 Alpha"),*reserved=zh::add("X 保留位，无源 Alpha"),
    *raw=zh::add("解码值 · 无色彩管理"),*sample=zh::add("像素 %i, %i    R %i    G %i    B %i"),
    *hover=zh::add("移至图片取样    左上角为原点"),
    *guide=zh::add("滚轮 缩放    中键 平移    F 适配    空格 1:1    0 RGB    1–4 单通道    5 透明合成"),
    *composite=zh::add("5  合成"),*fit=zh::add("适配"),*actual=zh::add("原大");

struct View {
    Picture pic;
    HistogramView histogram;
    TileView tiles;
    Texture2D texture{};
    Shader shader{};
    int location=-1,mode=0,exposure=0,hdrLocation=-1;
    bool reinhard=true;
    float zoom=1;
    Vector2 center{480,302};
    static constexpr Rectangle canvas{0,91,960,422};
    View(const std::string& path,const std::string& ext):pic(load(path,ext)) {
        // Keep HDR samples in a floating point texture. Ignore reserved X in all display modes.
        shader=LoadShaderFromMemory(nullptr,R"GLSL(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform int channelMode;
uniform vec2 hdrView; // exposure multiplier, Reinhard flag
out vec4 finalColor;
void main() {
    vec4 v=texture(texture0,fragTexCoord);
    if(hdrView.x>0.0) {
        vec3 raw=channelMode==0?v.rgb:vec3(v[channelMode-1]);
        if(any(isnan(raw)) || any(isinf(raw))) {
            finalColor=vec4(1,0,1,1);
            return;
        }
        if(channelMode==4) {
            finalColor=vec4(clamp(raw,0.0,1.0),1);
            return;
        }
        vec3 x=clamp(raw,0.0,1e30)*hdrView.x;
        x=hdrView.y>0.0?x/(1.0+x):min(x,vec3(1.0));
        v.rgb=mix(1.055*pow(x,vec3(1.0/2.4))-0.055,12.92*x,lessThanEqual(x,vec3(0.0031308)));
    }
    if(channelMode==5) finalColor=v;
    else if(channelMode==0) finalColor=vec4(v.rgb,1.0);
    else finalColor=vec4(vec3(v[channelMode-1]),1.0);
}
)GLSL");
        if(!shader.id || shader.id==rlGetShaderIdDefault()) throw Failure(Issue::Gpu);
        location=GetShaderLocation(shader,"channelMode");
        hdrLocation=GetShaderLocation(shader,"hdrView");
        if(location>=0 && hdrLocation>=0) {
            Image img{pic.rgba.data(),int(pic.width),int(pic.height),1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            if(!pic.linear.empty()) {
                img.data=pic.linear.data();
                img.format=pic.alpha?PIXELFORMAT_UNCOMPRESSED_R32G32B32A32:PIXELFORMAT_UNCOMPRESSED_R32G32B32;
            }
            texture=LoadTextureFromImage(img);
        }
        if(!texture.id) {UnloadShader(shader);throw Failure(Issue::Gpu);}
        SetTextureFilter(texture,TEXTURE_FILTER_POINT);
        SetTextureWrap(texture,TEXTURE_WRAP_CLAMP);
        mode=pic.alpha && !pic.exr?5:0;
        reset(false);
    }
    View(const View&)=delete;
    ~View() {UnloadTexture(texture);UnloadShader(shader);}
    void reset(bool one) {
        center={480,302};
        zoom=one?1.f:std::min(904.f/pic.width,390.f/pic.height)/tiles.n;
        tiles.focus=-1;
    }
    bool enabled(int i) const {
        if(!pic.rgba16.empty() && pic.layout[0]=='Y' && i>=1 && i<=3) return false;
        if(pic.exr && (i==5 || (pic.components==1 && i!=0))) return false;
        return i==0 || (i>0 && i<=int(pic.components)) || (i>=4 && pic.alpha);
    }
    void choose(int i) {if(enabled(i)) mode=i;}
    bool mipFailed=false;
    void change(int step,int layerStep,int faceStep) {
        auto bound=[](unsigned n,int delta,unsigned count) {
            return unsigned(std::clamp(int(n)+delta,0,int(count)-1));
        };
        unsigned target=bound(pic.level,step,pic.levels);
        unsigned layer=bound(pic.layer,layerStep,pic.layers);
        unsigned face=bound(pic.face,faceStep,pic.faces);
        if(target==pic.level && layer==pic.layer && face==pic.face) return;
        try {
            auto next=surface(pic,target,layer,face);
            Image img{next.rgba.data(),int(next.width),int(next.height),1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            if(!next.linear.empty()) {
                img.data=next.linear.data();
                img.format=PIXELFORMAT_UNCOMPRESSED_R32G32B32;
            }
            auto replacement=LoadTextureFromImage(img);
            if(!replacement.id) throw Failure(Issue::Gpu);
            SetTextureFilter(replacement,TEXTURE_FILTER_POINT);
            SetTextureWrap(replacement,TEXTURE_WRAP_CLAMP);
            UnloadTexture(texture);
            texture=replacement;
            bool resized=next.level!=pic.level;
            histogram.reset(center,zoom);
            tiles.stats.mode=tiles.focus=-1;
            pic=std::move(next);
            if(!enabled(mode)) mode=0;
            if(resized) reset(false);
            mipFailed=false;
        } catch(const std::exception&) {mipFailed=true;}
    }
    void draw() {
        auto mouse=GetMousePosition();
        bool multi=pic.layers>1 || pic.faces>1;
        if(pic.data) {
            int layer=int(IsKeyPressed(KEY_PAGE_DOWN))-int(IsKeyPressed(KEY_PAGE_UP));
            int face=int(IsKeyPressed(KEY_RIGHT))-int(IsKeyPressed(KEY_LEFT));
            int step=int(IsKeyPressed(KEY_RIGHT_BRACKET))-int(IsKeyPressed(KEY_LEFT_BRACKET));
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && mouse.y>=48 && mouse.y<78) {
                if(mouse.x>=500 && mouse.x<534) layer=-1;
                if(mouse.x>=638 && mouse.x<672) layer=1;
                if(mouse.x>=678 && mouse.x<712) face=-1;
                if(mouse.x>=762 && mouse.x<796) face=1;
                if(mouse.x>=804 && mouse.x<838) step=-1;
                if(mouse.x>=912 && mouse.x<946) step=1;
            }
            change(step,layer,face);
        }
        if(!histogram.dragging && (actions::formatKey(KEY_P) ||
           (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && mouse.x>=540 && mouse.x<680 && mouse.y<40))) {
            histogram.clear(center,zoom);
            histogram.tx=histogram.ty=0;
            tiles.n=tiles.n%3+1;reset(false);
        }
        if(actions::formatKey(KEY_B)) tiles.borders=!tiles.borders;
        bool overHistogram=histogram.update(pic,center,zoom,mouse,tiles.n);
        if(histogram.open || histogram.dragging) tiles.focus=-1;
        bool inside=!overHistogram && CheckCollisionPointRec(mouse,canvas);
        if(actions::formatKey(KEY_F) || actions::formatKey(KEY_SPACE)) histogram.clear(center,zoom);
        if(actions::formatKey(KEY_F)) reset(false);
        if(actions::formatKey(KEY_SPACE)) reset(true);
        for(int i=0;i<=5;++i) if(IsKeyPressed(KEY_ZERO+i)) choose(i);
        if(inside) {
            float wheel=GetMouseWheelMove();
            if(wheel) {
                float next=std::clamp(zoom*std::pow(1.25f,wheel),.01f,512.f);
                center=Vector2Add(mouse,Vector2Scale(Vector2Subtract(center,mouse),next/zoom));
                zoom=next;
            }
            if(IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) center=Vector2Add(center,GetMouseDelta());
        }
        DrawRectangle(0,0,960,91,ui::panel);
        DrawRectangle(0,513,960,87,ui::panel);
        std::string heading=pic.transcoded?TextFormat(basisTitle,pic.format.c_str(),pic.width,pic.height,
                            pic.layout.c_str(),unsigned(pic.bytes)):
                 TextFormat(pic.data?ddsTitle:title,pic.format.c_str(),pic.width,pic.height,pic.bits,pic.layout.c_str(),
                            unsigned(pic.bytes));
        int size=17;
        while(size>11 && ui::length(heading,size)>520) --size;
        ui::text(heading,18,12,size,ui::accent,520);
        ui::text(pic.exr && pic.components==1?without:pic.components==1?redOnly:pic.components==2?noBlue:pic.alpha1?oneBit:pic.alpha?withAlpha:pic.padding?reserved:without,720,12,16,pic.alpha?ui::accent:ORANGE);
        auto button=[&](int x,int w,const char* label,bool active,bool enabled) {
            Rectangle rect{float(x),48,float(w),30};
            bool over=enabled && CheckCollisionPointRec(mouse,rect);
            DrawRectangleRec(rect,active?ui::accent:over?Color{75,88,100,255}:ui::background);
            ui::text(label,x+11,54,15,!enabled?GRAY:active?BLACK:RAYWHITE);
            return over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        };
        bool onlyY=(pic.exr && pic.components==1) || (!pic.rgba16.empty() && pic.layout[0]=='Y');
        const char* names[]={onlyY?"0  Y":pic.components==1?"0  R":pic.components==2?"0  RG":"0  RGB","1  R","2  G","3  B","4  A",composite};
        for(int i=0;i<6;++i) if(button(18+i*80,74,names[i],mode==i,enabled(i))) choose(i);
        bool hdr=!pic.linear.empty();
        bool bc6=hdr && pic.data;
        if(bc6) {
            int delta=int(IsKeyPressed(KEY_EQUAL))-int(IsKeyPressed(KEY_MINUS));
            exposure=std::clamp(exposure+delta,-24,24);
            if(IsKeyPressed(KEY_T)) reinhard=!reinhard;
        } else if(hdr && mode==4) {
            ui::text(exrAlpha,504,54,15,ui::accent);
        } else if(hdr) {
            int delta=int(IsKeyPressed(KEY_RIGHT_BRACKET))-int(IsKeyPressed(KEY_LEFT_BRACKET));
            if(button(500,34,"-",false,exposure>-24)) --delta;
            if(button(612,34,"+",false,exposure<24)) ++delta;
            exposure=std::clamp(exposure+delta,-24,24);
            if(button(537,72,TextFormat("%+d EV",exposure),false,true)) exposure=0;
            if(button(652,98,reinhard?"Reinhard":hdrClip,reinhard,true) || IsKeyPressed(KEY_T)) reinhard=!reinhard;
        }
        if(hdr && !bc6) {
            const auto& st=pic.stats[mode];
            const char* range=!pic.exr?TextFormat(hdrRange,pic.minimum,pic.maximum):
                st.finite?TextFormat(hdrRange,st.low,st.high):exrNone;
            ui::text(range,753,54,14,ui::accent,201);
        } else if(multi) {
            button(500,34,"<",false,pic.layer>0);
            button(638,34,">",false,pic.layer+1<pic.layers);
            ui::text(TextFormat(layerLabel,pic.layer,pic.layers-1),537,54,14,ui::accent);
            if(pic.faces==6) {
                static constexpr const char* axes[]={"+X","-X","+Y","-Y","+Z","-Z"};
                button(678,34,"<",false,pic.face>0);
                button(762,34,">",false,pic.face<5);
                ui::text(axes[pic.face],720,54,16,ui::accent);
            } else ui::text(TextFormat("%.2f%%",zoom*100),690,53,15,RAYWHITE);
        } else {
            if(button(554,68,fit,false,true)) reset(false);
            if(button(629,68,actual,false,true)) reset(true);
            ui::text(TextFormat("%.2f%%",zoom*100),705,53,15,RAYWHITE);
        }
        if(pic.data) {
            button(804,34,"<",false,pic.level>0);
            button(912,34,">",false,pic.level+1<pic.levels);
            ui::text(TextFormat("M%u/%u",pic.level,pic.levels-1),842,54,15,ui::accent);
        }

        ui::text(TextFormat(tileLabel,tiles.n,tiles.n),548,12,16,tiles.n>1?ORANGE:ui::accent);
        if(tiles.n>1 && !histogram.open && !histogram.dragging) {
            if(tiles.stats.mode!=mode) tiles.focus=-1;
            tiles.stats.step(pic,mode);
            int k=IsKeyPressed(KEY_J)?0:IsKeyPressed(KEY_K)?1:-1;
            if(k>=0 && tiles.stats.ready(pic) && tiles.stats.axis[k].edge.finite) {
                tiles.focus=k;
                zoom=std::max(zoom,12.f);
                float line=tiles.stats.axis[k].edge.line+.5f;
                center={480+zoom*(pic.width*tiles.n*.5f-(k?line:pic.width)),
                        302+zoom*(pic.height*tiles.n*.5f-(k?pic.height:line))};
            }
        }
        float w=zoom*pic.width*tiles.n,h=zoom*pic.height*tiles.n;
        center.x=std::clamp(center.x,8-w*.5f,952+w*.5f);
        center.y=std::clamp(center.y,99-h*.5f,505+h*.5f);
        Rectangle dst{center.x-w*.5f,center.y-h*.5f,w,h};
        BeginScissorMode(0,91,960,422);
        if(mode==5) {
            int x=std::max(0,int(std::floor(dst.x))),y=std::max(91,int(std::floor(dst.y)));
            int right=std::min(960,int(std::ceil(dst.x+w))),bottom=std::min(513,int(std::ceil(dst.y+h)));
            for(int j=y/16*16;j<bottom;j+=16) for(int i=x/16*16;i<right;i+=16) {
                unsigned char v=((i+j)/16)%2?108:72;
                int a=std::max(i,x),b=std::max(j,y);
                DrawRectangle(a,b,std::min(i+16,right)-a,std::min(j+16,bottom)-b,{v,v,v,255});
            }
        }
        BeginShaderMode(shader);
        SetShaderValue(shader,location,&mode,SHADER_UNIFORM_INT);
        float display[]={hdr?std::ldexp(1.f,exposure):0.f,reinhard?1.f:0.f};
        SetShaderValue(shader,hdrLocation,display,SHADER_UNIFORM_VEC2);
        for(int j=0;j<tiles.n;++j) for(int i=0;i<tiles.n;++i) {
            Rectangle tile{dst.x+i*w/tiles.n,dst.y+j*h/tiles.n,w/tiles.n,h/tiles.n};
            DrawTexturePro(texture,{0,0,float(pic.width),float(pic.height)},tile,{0,0},0,WHITE);
        }
        EndShaderMode();
        tiles.overlay(pic,dst);
        EndScissorMode();
        histogram.draw(pic,{dst.x+histogram.tx*w/tiles.n,dst.y+histogram.ty*h/tiles.n,w/tiles.n,h/tiles.n},zoom);
        if(inside && CheckCollisionPointRec(mouse,dst)) {
            int x=std::clamp(int((mouse.x-dst.x)/zoom),0,int(pic.width)*tiles.n-1)%int(pic.width);
            int y=std::clamp(int((mouse.y-dst.y)/zoom),0,int(pic.height)*tiles.n-1)%int(pic.height);
            std::string line;
            if(!pic.rgba16.empty()) {
                auto v=pic.raw16(x,y);
                bool gray=pic.layout[0]=='Y';
                line=TextFormat("(%i,%i)",x,y);
                for(int c=0;c<(pic.alpha?4:3);++c) {
                    if(gray && (c==1 || c==2)) continue;
                    line+=TextFormat("   %c %u/%.6f",gray && !c?'Y':"RGBA"[c],unsigned(v[c]),v[c]/65535.);
                }
            } else if(hdr) {
                auto rgb=pic.rgb(x,y);
                line=TextFormat("(%i, %i)",x+pic.originX,y+pic.originY);
                for(unsigned c=0;c<pic.components+unsigned(pic.alpha);++c)
                    line+=TextFormat("   %c %.9g",pic.components==1?'Y':"RGBA"[c],rgb[c]);
            } else {
                auto v=pic.at(x,y);
                line=TextFormat(sample,x,y,v[0],v[1],v[2]);
                if(pic.components<3) {
                    auto s=sampleRG(pic,unsigned(x),unsigned(y));
                    line=TextFormat(rgValue,x,y,s[0]);
                    if(pic.components==2) line+=TextFormat("    G %.5f",s[1]);
                }
                if(pic.alpha || pic.padding) line+=TextFormat("    %s %i",pic.alpha?"A":"X",v[3]);
            }
            ui::text(line,18,529,!pic.rgba16.empty()?14:pic.exr?15:17,RAYWHITE,665);
        } else ui::text(pic.exr?exrHover:hover,18,529,16,LIGHTGRAY);
        ui::text(mipFailed?mipError:bc6?TextFormat(bc6Info,exposure,reinhard?"Reinhard":hdrClip):
                 !pic.rgba16.empty()?pngInfo:pic.exr?exrInfo:hdr?hdrInfo:pic.transcoded?lossy:pic.snorm?signedView:raw,690,529,16,mipFailed?ORANGE:ui::accent);
        if(histogram.open || histogram.dragging) histogram.footer(pic);
        else if(tiles.n>1) tiles.footer(pic);
        else if(!pic.rgba16.empty()) ui::text(pngGuide,18,566,16,LIGHTGRAY,930);
        else if(bc6) ui::text(TextFormat(bc6Guide,pic.minimum,pic.maximum),18,566,16,LIGHTGRAY,930);
        else if(pic.exr) {
            auto& s=pic.stats[mode];
            ui::text(TextFormat(exrGuide,s.negative,s.nan,s.posInf,s.negInf),18,566,16,LIGHTGRAY,930);
        } else ui::text(hdr?hdrGuide:multi?surfaceGuide:pic.data?ddsGuide:guide,18,566,16,LIGHTGRAY);
    }
};
}
