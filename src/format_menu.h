#pragma once
#include "menu.h"

namespace shell {
inline const char* formatWords=zh::add("菜单视图工具适配原大平铺边界直方图测距图层全显详情全部首层增大点减小点形状列表选件显隐颜色剖切点云曲线播放暂停");
// A small launcher leaves existing headers, panels and timelines in place.
// Materialize the active owner's rows only when opening.
struct FormatMenu {
    Menu& menu;
    const Controls& controls;
    bool right=false;
    bool begin(const Layout& layout,bool popup,actions::Binding& pending){
        using namespace actions;
        auto p=GetMousePosition();
        bool hot=CheckCollisionPointRec(p,formatTab);
        bool a=layout.codex();
        Color accent=a?Color{204,253,106,255}:Color{23,94,202,255};
        DrawRectangleRounded(formatTab,a?.85f:.23f,8,hot?accent:a?Color{24,26,34,255}:RAYWHITE);
        ui::text(a?"菜单  F10":"视图  F10",28,483,15,hot?(a?BLACK:WHITE):accent);
        if(a){
            auto quick=[&](Rectangle r,Binding b){
                bool over=CheckCollisionPointRec(p,r);
                DrawRectangleRounded(r,.85f,8,over?accent:Color{24,26,34,255});
                ui::text(b.label,int(r.x)+int(r.width-ui::length(b.label,14))/2,484,14,over?BLACK:WHITE);
                if(over&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT))menu.quickArmed=b.key;
                if(over&&IsMouseButtonReleased(MOUSE_BUTTON_LEFT)&&menu.quickArmed==b.key)pending=b;
            };
            quick(quickHelp,help);
        }
        if(!IsMouseButtonDown(MOUSE_BUTTON_LEFT))menu.quickArmed=0;
        right=popup&&p.x>2&&p.x<957&&p.y>155&&p.y<470&&IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
        if(!right&&!pressed(actions::menu)&&!(hot&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT)))return false;
        if(IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)||(right&&IsMouseButtonDown(MOUSE_BUTTON_LEFT)))return false;
        menu.last=p;menu.dark=a;menu.compact=true;
        for(auto& list:menu.lists)list.clear();
        menu.lists[File].push_back({actions::openFile,false,nullptr});
        menu.settingsRows();
        menu.lists[Help]={{help,false,nullptr},{guide,false,nullptr}};
        return true;
    }
    void add(actions::Binding b,bool checked=false,int tab=Display){
        menu.lists[tab].push_back({b,checked,nullptr});
    }
    void key(int code,const char* text,bool checked=false,int tab=Display){
        add({actions::Group::Format,code,text},checked,tab);
    }
    void view(Command cmd){
        add(actions::binding(cmd,false),Layout::active(cmd,controls));
    }
    void open(Color background){
        auto& rows=menu.lists[Context];
        for(int tab:{Display,Tools}){
            auto& list=menu.lists[tab];
            if(list.empty())continue;
            auto i=rows.size();
            rows.insert(rows.end(),list.begin(),list.end());
            rows[i].section=titles[tab];
        }
        if(menu.lists[Display].empty())return;
        rlDrawRenderBatchActive();
        auto image=LoadImageFromScreen();
        if(!image.data)return;
        bool blank=image.width==960&&image.height==600;
        if(right)for(int y=-2;blank&&y<=2;y++)for(int x=-2;x<=2;x++){
            auto c=GetImageColor(image,int(menu.last.x)+x,int(menu.last.y)+y);
            if(!ground::background(c,background,controls.grid))blank=false;
        }
        if(!right||blank)menu.backdrop=LoadTextureFromImage(image);
        UnloadImage(image);
        if(!menu.opened())return;
        menu.current=right?Context:Display;
        menu.armed=-1;menu.index=0;menu.mouse=right;menu.position();
        SetExitKey(KEY_NULL);
    }
};
}
