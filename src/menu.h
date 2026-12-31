#pragma once
#include "layout.h"
#include "ground.h"
#include "view.h"
#include "ruler/core.h"
#include <array>

namespace shell {
#ifdef _WIN32
inline const char* shellCopy=zh::add(actions::shellSettings.label);
#endif
inline const char* menuCopy=zh::add("场景显示单位无源单位时假定米厘米毫米英寸英尺地面网格间距统计与尺寸原面三角面初始跨度菜单文件打开受限另存编辑视图工具设置帮助表面显示叠加层视口导航白模线框双面人形检查聚焦变换栏撤销保存项目载入项目缩略图材质顶点色角点法线测距贴图尺寸信息切换布局快捷键使用引导模型操作移动旋转缩放");
enum Section {File,Edit,Display,Tools,Settings,Help,Context,Appearance};
inline const char* titles[]={"文件","编辑","视图","工具","设置","帮助","视图设置"};
struct Menu {
    struct Item {actions::Binding action;bool checked;const char* section;};
    std::array<std::vector<Item>,8> lists;
    Texture2D backdrop{};
    int current=Display,index=0,anchor=0,top=0;
    bool dark=false,compact=false,mouse=false;
    int armed=-1,quickArmed=0;
    Vector2 last{};
    static constexpr int width=254;
    void settingsRows(){
        using namespace actions;
        lists[Settings].push_back({{Group::Settings,-2,"首选项 ..."},false,nullptr});
        lists[Appearance]={
            {{Group::Settings,dark?-3:KEY_F6,"创意版"},dark,"首选项 / 外观"},
            {{Group::Settings,dark?KEY_F6:-3,"极简版"},!dark,nullptr}
        };
#ifdef _WIN32
        lists[Settings].push_back({actions::shellSettings,false,nullptr});
#endif
    }
    bool opened()const{return backdrop.id!=0;}
    void close(){
        quickArmed=0;
        if(opened()){UnloadTexture(backdrop);backdrop={};SetExitKey(KEY_ESCAPE);}
    }
    int tab(int i)const{return (dark?132:10)+i*79;}
    int tabAt(Vector2 pos)const{
        if(pos.y<0||pos.y>=38)return -1;
        for(int i=0;i<Context;i++)if(!lists[i].empty()&&pos.x>=tab(i)&&pos.x<tab(i)+76)return i;
        return -1;
    }
    // Regenerate on demand, so changes to the document cannot leave stale rows.
    template<class Add> static void overlays(const Controls& c,bool statistics,Add add){
        add(actions::stats,statistics);
        add(actions::grid,c.grid);
        if(c.grid){
            auto step=actions::spacing;
            step.label=c.spacing==0?"网格间距 1/10 Shift+F3":c.spacing==1?"网格间距 1/5 Shift+F3":"网格间距 1/20 Shift+F3";
            add(step,false);
        }
    }
    void build(const Controls& ctl,bool fbx,bool editable,bool undoable,bool pane,bool canThumb,
               bool human,bool dimensions,bool measure,bool normals,bool hasUV,bool colors,bool textures,
               bool cornersAvailable,bool surface,bool hasProject){
        using namespace actions;
        for(auto& l:lists)l.clear();
        auto add=[&](int section,Binding action,bool on=false,const char* heading=nullptr){
            lists[section].push_back({action,on,heading});
        };
        add(File,openFile);
        if(editable){
#ifdef FACET_STATIC_FBX_SAVE
            add(File,exportCopy);
#endif
            add(File,save);if(hasProject)add(File,load);
            if(canThumb){add(File,thumbWhite);add(File,thumbMaterial);if(colors)add(File,thumbVertex);}
            add(Edit,panel,pane);
            if(!ctl.maps&&!ctl.uv){add(Edit,move);add(Edit,rotate);add(Edit,scale);}
            if(undoable)add(Edit,undo);
        }
        auto view=[&](Command k,const char* heading=nullptr){
            add(Display,binding(k,fbx),Layout::active(k,ctl),heading);
        };
        if(surface){
            view(Command::White,"表面显示");view(Command::Wire);view(Command::Both);
            view(Command::Normals,"叠加层");
            if(cornersAvailable)add(Display,corners,normals);
            auto ref=binding(Command::Human,fbx);
            ref.label=ctl.human==Reference::Beside?"人比 · 模型旁 F7":
                      ctl.human==Reference::Off?"人比 · 关闭 F7":
                      human?"人比 · 场景 F7":"人比 · 假定 F7";
            add(Display,ref,ctl.human!=Reference::Off);
        }
        overlays(ctl,dimensions,[&](Binding b,bool on){add(Display,b,on);});
        if(surface)add(Display,actions::extents,ctl.extents);
        view(Command::Focus,"视口导航");
        lists[Context]=lists[Display];
        if(fbx)add(Tools,binding(Command::Inspect,true),ctl.inspect);
        if(surface){
            if(hasUV)add(Tools,binding(Command::UV,fbx),ctl.uv);
            if(colors)add(Tools,binding(Command::Vertex,fbx),ctl.vertex);
            if(textures)add(Tools,binding(Command::Maps,fbx),ctl.maps);
            if(measure||(!pane&&!ctl.maps&&!ctl.uv&&!(fbx&&ctl.inspect)))add(Tools,actions::measure,measure);
        }
        settingsRows();
        for(int i=0;i<lengths::count;i++)
            add(Settings,unitChoice(i,false),ctl.units.display==i,i?nullptr:"场景显示单位");
        if(!human)for(int i=0;i<lengths::count;i++)
            add(Settings,unitChoice(i,true),ctl.units.assumed==i,i?nullptr:"无源单位时假定");
        add(Help,help);add(Help,guide);
    }
    void bar(bool active){
        if(compact&&!active)return;
        Color fg=dark?RAYWHITE:Color{37,43,56,255};
        Color hot=dark?Color{204,253,106,255}:Color{23,94,202,255};
        if(compact)DrawRectangle(0,0,960,42,dark?Color{24,26,34,255}:RAYWHITE);
        for(int i=0;i<Context;i++){
            if(lists[i].empty())continue;
            bool on=active&&(current==i||(current==Appearance&&i==Settings));
            if(on||tabAt(GetMousePosition())==i)
                DrawRectangleRounded({float(tab(i)),6,74,32},.38f,6,Fade(hot,dark?.16f:.10f));
            ui::text(titles[i],tab(i)+20,12,16,on?hot:fg);
        }
    }
    // Only an actual background pixel with no mesh hit is a blank click.
    static bool blank(const Image& image,Vector2 p,Color bg,const View& view,const Controls& c,const Bounds& base){
        if(image.width!=960||image.height!=600)return false;
        for(int y=-2;y<=2;y++)for(int x=-2;x<=2;x++){
            auto pixel=GetImageColor(image,int(p.x)+x,int(p.y)+y);
            if(!ground::background(pixel,bg,c.grid))return false;
        }
        auto ray=GetScreenToWorldRay(p,c.camera());
        // Large models: outside the current world AABB is sufficient.
        // An ambiguous hit stays closed. No additional geometry or full scan.
        if(view.points.size()>=3000000){
            auto o=base.center();
            auto local=[&](Point p){return Vector3{float((p.x-o.x)/base.span),
                float((p.y-o.y)/base.span),float((p.z-o.z)/base.span)};};
            Vector3 pad{.0001f,.0001f,.0001f};
            BoundingBox box{Vector3Subtract(local(view.bounds.lo),pad),Vector3Add(local(view.bounds.hi),pad)};
            return !GetRayCollisionBox(ray,box).hit;
        }
        ruler::Hit hit{ray,-Vector3DotProduct(ray.direction,c.direction()),rlGetCullDistanceNear(),rlGetCullDistanceFar()};
        for(size_t i=0;i+2<view.points.size();i+=3){
            hit.offer(view.points[i],view.points[i+1],view.points[i+2],true);
            if(hit.found)return false;
        }
        return true;
    }
    void position(){
        int height=16;
        for(auto& item:lists[current])height+=34+(item.section?29:0);
        anchor=std::clamp(current==Context?int(last.x):tab(current==Appearance?Settings:current),6,954-width);
        top=std::clamp(current==Context?int(last.y):45,6,594-height);
    }
    template<class Populate>
    void begin(const Layout& l,const Controls& c,const View& view,const Bounds& base,bool canPopup,bool small,Populate populate){
        dark=l.codex();compact=small;
        last=GetMousePosition();
        bool right=canPopup&&IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)&&last.x>=2&&last.x<958&&last.y>=160&&
                   last.y<(small||dark?504:598);
        bool keyboard=actions::pressed(actions::menu)||(small&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&CheckCollisionPointRec(last,{52,506,114,28}));
        bool attempt=keyboard||right||(!small&&last.y<40&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
        populate(attempt);
        bar(false);
        int chosen=keyboard?Display:right?Context:
            (!compact&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT)?tabAt(last):-1);
        if(chosen<0||IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)||(right&&IsMouseButtonDown(MOUSE_BUTTON_LEFT)))return;
        rlDrawRenderBatchActive();
        Image image=LoadImageFromScreen();
        if(!image.data)return;
        if(chosen!=Context||blank(image,last,l.background(),view,c,base))backdrop=LoadTextureFromImage(image);
        UnloadImage(image);
        if(!opened())return;
        current=chosen;armed=-1;index=0;mouse=!keyboard;position();
        SetExitKey(KEY_NULL);
    }
    // Returns the registered action, never a synthesized input event.
    actions::Binding frame(){
        actions::Binding result{};
        Vector2 p=GetMousePosition();
        int delta=IsKeyPressed(KEY_RIGHT)-IsKeyPressed(KEY_LEFT);
        int step=IsKeyPressed(KEY_DOWN)-IsKeyPressed(KEY_UP);
        bool moved=p.x!=last.x||p.y!=last.y;
        bool click=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        if(moved)mouse=true;
        if(delta||step)mouse=false;
        int tabIndex=current==Context?-1:tabAt(p);
        if(current==Appearance&&delta){current=Settings;index=0;position();}
        else if(current!=Context&&delta){
            do current=(current+delta+Context)%Context;while(lists[current].empty());
            index=0;position();
        }else if(tabIndex>=0&&tabIndex!=current&&(moved||click)){
            current=tabIndex;index=0;position();
        }
        last=p;
        auto& list=lists[current];
        int count=int(list.size()),h=16+34*count;
        for(auto& row:list)if(row.section)h+=29;
        index=(index+step+count)%count;
        bool cancel=IsKeyPressed(KEY_ESCAPE)||IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)||actions::pressed(actions::menu);
        bool release=IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
        if(delta||step||tabIndex>=0)armed=-1;
        bool enter=IsKeyPressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER);
        if(click&&tabIndex<0)cancel=true;
        BeginDrawing();
        ClearBackground(BLACK);
        DrawTexture(backdrop,0,0,WHITE);
        if(current!=Context)bar(true);
        Color bg=dark?Color{30,32,42,255}:Color{248,249,252,255};
        Color fg=dark?RAYWHITE:Color{35,42,55,255};
        Color hot=dark?Color{204,253,106,255}:Color{22,94,201,255};
        for(int i=6;i>0;i-=2)DrawRectangleRounded({float(anchor-i),float(top-i+3),float(width+2*i),float(h+2*i)},.1f,8,Fade(BLACK,.08f));
        DrawRectangleRounded({float(anchor),float(top),width,float(h)},.1f,8,bg);
        int y=top+8;
        for(int i=0;i<count;++i){
            auto& row=list[i];
            if(row.section){ui::text(row.section,anchor+16,y+5,14,hot);y+=29;}
            Rectangle rec{float(anchor+7),float(y),width-14,32};
            bool hover=CheckCollisionPointRec(p,rec);
            if(hover&&mouse)index=i;
            if((mouse&&hover)||(!mouse&&index==i))DrawRectangleRounded(rec,.32f,6,Fade(hot,.15f));
            if(row.checked){
                DrawCircle(anchor+20,y+16,5,hot);
                DrawCircle(anchor+20,y+16,2,bg);
            }
            std::string name=row.action.label;
            size_t gap=name.rfind(' ');
            if(gap!=std::string::npos){
                auto key=name.substr(gap+1);
                name.resize(gap);
                int w=ui::length(key,14)+14;
                DrawRectangleRounded({float(anchor+width-17-w),float(y+4),float(w),24},.4f,6,Fade(fg,.08f));
                ui::text(key,anchor+width-10-w,y+7,14,fg);
            }
            ui::text(name,anchor+32,y+6,16,fg,gap==std::string::npos?width-52:136);
            if(click&&hover){armed=i;cancel=false;}
            if(release&&hover&&armed==i)result=row.action;
            y+=34;
        }
        if(enter)result=list[index].action;
        if(release)armed=-1;
        if(actions::pressed(actions::openFile))result=actions::openFile;
        if(actions::pressed(actions::help))result=actions::help;
        if(actions::pressed(actions::guide))result=actions::guide;
        if(actions::pressed(actions::layout))result=actions::layout;
        if(IsKeyDown(KEY_F1))cancel=true;
        EndDrawing();
        if(cancel)result={};
        if(result.key==-2){
            current=Appearance;index=0;armed=-1;position();return {};
        }
        if(cancel||result.key)close();
        if(result.key==-3)return {};
        return result;
    }
};
}
