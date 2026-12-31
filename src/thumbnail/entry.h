#pragma once
#include "../commands.h"
#include "local.h"
#include "../labels.h"
#include <iostream>
namespace thumb {
inline const char* guide=zh::add("F8 白模  F9 材质  Ctrl+F9 顶点色"),
    *shift=zh::add("加 Shift 保存透明背景 PNG"),
    *material=zh::add("已保存材质缩略图"),*vertex=zh::add("已保存顶点色缩略图"),
    *fallback=zh::add(" · 基础贴图不可用，已用底色"),
    *unapplied=zh::add(" · 独立透明图未应用"),
    *noVertex=zh::add("模型没有顶点色，未保存"),
    *saved=zh::add("已保存白模缩略图"),*exists=zh::add("同名文件已存在，未覆盖"),
    *invalid=zh::add("需要可读取的 FBX 和新的 PNG 路径"),
    *failed=zh::add("无法渲染可见网格或编码 PNG"),
    *writeError=zh::add("无法写入 PNG，请检查输出目录");
inline const char* message(Result r) {
    const char* messages[]={saved,exists,invalid,failed,writeError};
    return messages[int(r)];
}
inline std::string report(Result result,Style style,const Scene& scene,const maps::Bank& bank) {
    if(style==Style::Vertex && result==Result::Render && !scene.colorSets) return noVertex;
    if(result!=Result::Ok || style==Style::White) return message(result);
    if(style==Style::Vertex) return vertex;
    std::string line=material;
    if(std::any_of(scene.surfaces.begin(),scene.surfaces.end(),[&](const Surface& f){
        return f.texture>=0 && (!f.uv || !bank.items.at(f.texture).texture.id);
    })) line+=fallback;
    if(std::any_of(scene.textures.begin(),scene.textures.end(),[](const TextureInfo& t){
        return t.unresolvedOpacity || t.role.find("TransparentColor")!=std::string::npos;
    })) line+=unapplied;
    return line;
}
inline bool options(int argc,char** argv,Style& style,bool& alpha) {
    for(int i=4;i<argc;i++) {
        std::string option=argv[i];
        if(option=="--transparent" && !alpha) alpha=true;
        else if(option=="--material" && style==Style::White) style=Style::Material;
        else if(option=="--vertex" && style==Style::White) style=Style::Vertex;
        else {
            return false;
        }
    }
    return true;
}
inline fs::path destination(fs::path path,Style style,bool alpha) {
    if(style==Style::White) path.replace_extension(alpha?".transparent.png":".thumb.png");
    else if(style==Style::Material) path.replace_extension(alpha?".material.transparent.png":".material.png");
    else path.replace_extension(alpha?".vertex.transparent.png":".vertex.png");
    return path;
}
inline Result generate(const fs::path& input,const fs::path& output,Style style,bool alpha,bool batchMode) {
    auto name=input.u8string();
    Scene scene=loadFbx(name.c_str(),batchMode);
    View view(scene);
    Scene empty;
    Budget budget;
    maps::Bank bank(style==Style::Material?scene:empty,name.c_str(),batchMode?&budget:nullptr);
    auto result=render(scene,view,output,alpha,style,bank);
    std::cerr<<report(result,style,scene,bank)<<"  "<<name<<" -> "<<output.u8string()<<'\n';
    return result;
}
inline int command(int argc,char** argv) {
    bool alpha=false;
    Style style=Style::White;
    if((argc==5||argc==6) && std::string(argv[4])=="--local-material" &&
       (argc==5||std::string(argv[5])=="--transparent")){
        Result r=Result::Invalid;
        try { r=localThumbnail(argv[1],argv[3],argc==6); }
        catch(const std::exception& e){ std::cerr<<e.what()<<'\n'; }
        if(r!=Result::Ok)std::cerr<<message(r)<<'\n';
        return int(r);
    }
    if(argc<4 || !options(argc,argv,style,alpha)) {
        std::cerr<<"Facet input.fbx --thumbnail output.png [--material | --local-material | --vertex] [--transparent]\n";
        return 2;
    }
    Result result=Result::Invalid;
    try {
        auto input=fs::u8path(argv[1]),output=fs::u8path(argv[3]);
        if(extension(input,".fbx") && fs::is_regular_file(input) && extension(output,".png")) {
            return int(generate(input,output,style,alpha,false));
        }
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';}
    std::cerr<<message(result)<<'\n';
    return int(result);
}
struct Panel {
    std::string notice;
    double until=0;
    void poll(const Scene& scene,const View& view,const std::string& source,maps::Bank& bank) {
        bool white=actions::requested(actions::thumbWhite);
        bool vertex=actions::requested(actions::thumbVertex);
        bool fromMenu=white||vertex||actions::requested(actions::thumbMaterial);
        if(!fromMenu){
            if(actions::selected.key||(!IsKeyPressed(KEY_F8)&&!IsKeyPressed(KEY_F9)))return;
            white=IsKeyPressed(KEY_F8);
            vertex=IsKeyDown(KEY_LEFT_CONTROL)||IsKeyDown(KEY_RIGHT_CONTROL);
        }
        Style style=white?Style::White:vertex?Style::Vertex:Style::Material;
        bool alpha=!fromMenu&&(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT));
        auto path=destination(fs::u8path(source),style,alpha);
        Result result;
        try {result=render(scene,view,path,alpha,style,bank);}
        catch(const std::exception&) {result=Result::Write;}
        notice=report(result,style,scene,bank)+"  "+path.u8string();
        until=GetTime()+5;
        std::cerr<<notice<<'\n';
    }
    void draw(bool hints=true) const {
        if(hints)ui::text(guide,683,507,14,ui::accent,272);
        if(hints)ui::text(shift,683,529,14,LIGHTGRAY,272);
        if(GetTime()<until) {
            DrawRectangle(0,184,960,30,ui::panel);
            ui::text(notice,18,191,16,RAYWHITE,924);
        }
    }
};
}
