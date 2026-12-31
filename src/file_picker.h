#pragma once
#include "ui.h"
#include <filesystem>
#include <memory>
#include <string_view>

namespace picker {
namespace fs=std::filesystem;
inline const char* title=zh::add("打开文件  Ctrl+O");
inline const char* failed=zh::add("无法打开所选文件或目录，请检查路径、格式与权限");
inline constexpr char patterns[]=
    "*.fbx;*.obj;*.gltf;*.glb;*.3ds;*.wrl;*.vrml;*.off;*.coff;*.stl;*.ply;*.xyz;*.xyzrgb;*.pcd;"
    "*.gcode;*.gco;*.dxf;*.kicad_pcb;*.gbr;*.ger;*.gtl;*.gbl;*.gko;*.gm1;*.drl;*.xln;"
    "*.tga;*.bmp;*.dds;*.ktx2;*.hdr"
#ifdef FACET_RASTER_CODEC
    ";*.png;*.jpg;*.jpeg"
#endif
#ifdef PICK_FACET_3MF
    ";*.3mf"
#endif
#ifdef PICK_FACET_AMF
    ";*.amf"
#endif
#ifdef PICK_FACET_DAE
    ";*.dae"
#endif
#ifdef PICK_FACET_EXPAT
    ";*.x3d"
#endif
#ifdef PICK_FACET_EXR
    ";*.exr"
#endif
#ifdef FACET_OCCT
    ";*.step;*.stp;*.iges;*.igs"
#endif
#ifdef FACET_SVG
    ";*.svg"
#endif
#ifdef FACET_ALEMBIC
    ";*.abc"
#endif
#ifdef FACET_OPENUSD
    ";*.usd;*.usda;*.usdc;*.usdz"
#endif
    ;
inline bool supported(const fs::path& file,bool project){
    auto ext=file.extension().u8string();
    if(ext.empty()||ext.size()>16||ext.find_first_of(";*")!=std::string::npos)return false;
    for(char& ch:ext)if(ch>='A'&&ch<='Z')ch+=32;
    static const std::string filters=std::string(patterns)+";";
    return (project&&ext==".facet")||filters.find("*"+ext+";")!=std::string::npos;
}
#ifdef _WIN32
std::string native(void*,const std::string&,const fs::path&);
#else
inline const char *back=zh::add("上一级"),*cancel=zh::add("取消 Esc"),
    *choose=zh::add("打开"),*tips=zh::add("单击或上下键选择    回车打开    退格返回    Ctrl+V 粘贴本地绝对路径"),
    *limit=zh::add("仅列前 4096 个目录项中的支持格式，可直接粘贴路径"),
    *none=zh::add("这里没有支持的文件");
struct Browser {
    struct Entry {fs::path file;bool folder;};
    std::vector<Entry> entries;
    int index=0,top=0;
    bool more=false,project=false;
    fs::path dir;
    const char* warning=nullptr;
    std::unique_ptr<ui::Labels> labels;
    static constexpr int rows=10;
    void list(const fs::path& path){
        std::vector<Entry> next;
        int scanned=0;
        for(auto& item:fs::directory_iterator(path)){
            if(++scanned>4096)break;
            auto name=item.path().filename().native();
            if(name.empty()||name.front()=='.'||name.find_first_of("\n\r\t")!=std::string::npos)continue;
            std::error_code ec;
            auto type=item.symlink_status(ec);
            if(fs::is_directory(type)||(fs::is_regular_file(type)&&supported(item.path(),project)))
                next.push_back({item.path(),fs::is_directory(type)});
        }
        std::sort(next.begin(),next.end(),[](const Entry& a,const Entry& b){
            return a.folder!=b.folder?a.folder>b.folder:a.file<b.file;
        });
        dir=path;entries.swap(next);top=index=0;more=scanned>4096;warning=nullptr;
        Scene names;names.hierarchy.push_back(dir.u8string());
        for(auto& e:entries)names.hierarchy.push_back(e.file.filename().u8string());
        labels=std::make_unique<ui::Labels>(names);
    }
    std::string run(const fs::path& start,bool& quit){
        list(start);
        bool armed=false;
        for(;;){
            auto pos=GetMousePosition();
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT))armed=true;
            bool click=armed&&IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
            if(!IsMouseButtonDown(MOUSE_BUTTON_LEFT))armed=false;
            int n=int(entries.size());
            auto step=[](int k){return int(IsKeyPressed(k)||IsKeyPressedRepeat(k));};
            int shift=step(KEY_DOWN)-step(KEY_UP)+rows*(step(KEY_PAGE_DOWN)-step(KEY_PAGE_UP))-int(GetMouseWheelMove()*3);
            index=std::clamp(index+shift,0,std::max(0,n-1));
            top=std::clamp(top,std::max(0,index-rows+1),index);
            BeginDrawing();ClearBackground({34,37,47,255});
            auto button=[&](int x,int y,const char* text){
                Rectangle r{float(x),float(y),126,35};
                bool hit=CheckCollisionPointRec(pos,r);
                DrawRectangleRounded(r,.35f,5,hit?ui::accent:Color{65,71,88,255});
                ui::text(text,x+15,y+7,16,hit?BLACK:RAYWHITE);
                return hit&&click;
            };
            ui::text(title,48,27,21,ui::accent);
            bool parent=button(780,20,back)||IsKeyPressed(KEY_BACKSPACE);
            bool stop=button(640,539,cancel)||IsKeyPressed(KEY_ESCAPE);
            bool enter=button(780,539,choose)||IsKeyPressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER);
            ui::text(warning?warning:more?limit:tips,48,500,16,warning||more?ORANGE:LIGHTGRAY);
            if(!n)ui::text(none,52,130,17,LIGHTGRAY);
            auto saved=ui::current;
            if(labels->font.texture.id)ui::current=labels->font;
            // Show the directory tail even on paths wider than the viewport.
            auto full=dir.u8string();
            int width=ui::length(full,16);
            BeginScissorMode(48,62,862,32);
            ui::text(full,48-std::max(0,width-860),69,16,LIGHTGRAY);
            EndScissorMode();
            for(int i=top;i<std::min(n,top+rows);i++){
                int y=104+38*(i-top);
                Rectangle r{48,float(y),860,36};
                bool hover=CheckCollisionPointRec(pos,r);
                if(hover&&click)index=i;
                if(i==index||hover)DrawRectangleRec(r,i==index?Color{48,88,116,255}:Color{55,58,70,255});
                auto& item=entries[i];
                ui::text(item.folder?"/":"·",62,y+6,17,ui::accent);
                ui::text(item.file.filename().u8string(),92,y+6,17,item.folder?ui::accent:RAYWHITE,800);
            }
            ui::current=saved;
            EndDrawing();
            if(WindowShouldClose()){quit=true;return {};}
            if(stop)return {};
            try{
                fs::path target;
                if(parent)target=dir.parent_path();
                else if(enter&&n)target=entries[index].file;
                else if(IsKeyPressed(KEY_V)&&actions::modifiers()==actions::Ctrl){
                    auto raw=GetClipboardText();
                    if(raw&&*raw=='/'&&std::string_view(raw).size()<4096)target=raw;
                    else {warning=failed;continue;}
                }else continue;
                auto type=fs::symlink_status(target);
                if(fs::is_directory(type))list(target);
                else if(fs::is_regular_file(type)&&supported(target,project))return target.u8string();
                else warning=failed;
            }catch(const fs::filesystem_error&){warning=failed;}
        }
    }
};
#endif
inline std::string pick(const fs::path& folder,bool project,bool& quit){
#ifdef _WIN32
    (void)quit;
    auto name=native(GetWindowHandle(),std::string(patterns)+(project?";*.facet":""),folder);
    if(name.empty())return {};
    auto file=fs::u8path(name);
    if(!supported(file,project)||!fs::is_regular_file(fs::symlink_status(file)))throw std::runtime_error("invalid path");
    return name;
#else
    Browser box;box.project=project;
    return box.run(folder,quit);
#endif
}
}
