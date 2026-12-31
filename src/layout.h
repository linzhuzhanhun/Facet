#pragma once
#include "input.h"
#include "labels.h"

namespace shell {
inline const char* copy=zh::add("创意版极简版首选项外观切换布局帮助视图工具模型检查返回关闭界面聚焦白模线框双面贴图顶点色面法线人形统计高度中键环绕平移滚轮缩放左右调灯快捷键按住拖入文件打开当前操作");
enum class Style { Minimal, Codex };

struct Layout {
    Style style=Style::Codex;

    bool help=false;
    bool codex()const{return style==Style::Codex;}
    void swap(){
        style=codex()?Style::Minimal:Style::Codex;
    }
    void toggleHelp(){
        help=!help;
        SetExitKey(help?KEY_NULL:KEY_ESCAPE);
    }
    // Run before the document polls. A pinned help page exclusively owns input.
    bool poll(bool modal,bool model){
        if(help){
            if(actions::pressed(actions::help)||IsKeyPressed(KEY_ESCAPE)||
               IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)||IsMouseButtonPressed(MOUSE_BUTTON_LEFT))toggleHelp();
            return true;
        }
        if(modal||IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)||IsMouseButtonDown(MOUSE_BUTTON_LEFT)||
           IsMouseButtonDown(MOUSE_BUTTON_RIGHT))return false;
        if(actions::pressed(actions::help)){toggleHelp();return true;}
        if(model&&actions::pressed(actions::layout))swap();
        return false;
    }
    Color background()const{return codex()?Color{42,43,56,255}:Color{99,103,109,255};}
    static bool active(Command k,const Controls& c){
        switch(k){
        case Command::Human:return c.human!=Reference::Off;
        case Command::Wire:return c.wire;
        case Command::White:return c.white;
        case Command::Both:return c.both;
        case Command::Inspect:return c.inspect;
        case Command::Vertex:return c.vertex;
        case Command::Maps:return c.maps;
        case Command::UV:return c.uv;
        case Command::Normals:return c.normals;
        default:return false;
        }
    }
    // Layout changes never touch Controls. Mouse and key actions use the same executor.
    void draw(Controls& c,bool fbx,bool disabled,bool lockHuman,bool rail=false){
        const bool compact=!fbx;
        const bool a=codex();
        const Color bg=a?Color{24,26,34,255}:Color{244,246,249,255};
        const Color fg=a?RAYWHITE:Color{38,44,53,255};
        const Color hot=a?Color{204,253,106,255}:Color{23,94,202,255};
        int y=compact?506:0,h=compact?28:46;
        DrawRectangle(0,y,960,h,bg);
        auto button=[&](int x,int w,const char* label,bool on=false,bool enabled=true){
            Rectangle r{float(x),float(y+3),float(w),float(h-6)};
            bool hover=enabled&&!disabled&&CheckCollisionPointRec(GetMousePosition(),r);
            if(on||hover)DrawRectangleRounded(r,a?.9f:.28f,8,on?hot:Fade(hot,.20f));
            int size=compact?14:16;
            ui::text(label,x+(w-ui::length(label,size))/2,y+(h-size)/2-1,size,
                     !enabled||disabled?GRAY:on?bg:fg);
            return hover&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        };
        if(a){
            for(int i=0;i<3;i++)DrawLineEx({float(15+i*7),float(y+h/2+8-i*3)},
              {float(22+i*7),float(y+h/2-8)},3,hot);
            if(rail){
                DrawText("FACET",54,14,18,fg);
                DrawRectangleRounded({12,164,94,210},.25f,8,bg);
                int index=0;
                for(auto k:{Command::Maps,Command::UV,Command::Vertex}){
                    y=168+index*68;h=64;
                    Rectangle r{16,float(y),86,64};
                    bool hover=!disabled&&CheckCollisionPointRec(GetMousePosition(),r);
                    bool on=active(k,c);
                    if(on||hover)DrawRectangleRounded(r,.3f,8,on?hot:Fade(hot,.2f));
                    Color color=on?bg:fg;
                    int cy=y+19;
                    if(index==0){
                        for(int j=-1;j<=1;++j){
                            DrawLine(49,cy+5*j-2,59,cy+5*j+3,color);
                            DrawLine(59,cy+5*j+3,69,cy+5*j-2,color);
                        }
                    }else if(index==1){
                        DrawRectangleLines(50,cy-9,19,19,color);
                        DrawLine(50,cy-9,68,cy+9,color);
                        DrawLine(50,cy,68,cy,color);DrawLine(59,cy-9,59,cy+9,color);
                    }else{
                        DrawCircle(59,cy-5,5,{255,118,102,255});
                        DrawCircle(53,cy+5,5,{88,215,167,255});
                        DrawCircle(65,cy+5,5,{116,163,245,255});
                    }
                    auto label=actions::binding(k,true).label;
                    ui::text(label,59-ui::length(label,14)/2,y+36,14,color);
                    if(hover&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT))c.execute(k);
                    ++index;
                }
                y=0;h=46;
            }
        }
        if(compact)button(52,114,actions::menu.label);
        if(fbx&&a&&!rail)DrawText("FACET",54,14,18,fg);
        if(fbx&&a&&!lockHuman&&button(624,110,actions::binding(Command::Human,true).label,c.human!=Reference::Off))c.execute(Command::Human);
        if(button(849,102,actions::help.label))toggleHelp();
    }
    void dock(Controls& c,bool disabled,bool rail){
        if(!codex())return;
        constexpr Color lime{204,253,106,255},bg{24,26,34,255};
        DrawRectangleRounded({10,506,470,44},1,10,bg);
        int x=15;
        for(auto k:{rail?Command::White:Command::Inspect,Command::Wire,Command::Both,Command::Normals}){
            int width=k==Command::Normals?151:99;
            Rectangle r{float(x),511,float(width),34};
            bool hover=!disabled&&CheckCollisionPointRec(GetMousePosition(),r);
            if(active(k,c)||hover)DrawRectangleRounded(r,1,9,active(k,c)?lime:Fade(lime,.2f));
            auto label=actions::binding(k,true).label;
            ui::text(label,x+(width-ui::length(label,15))/2,519,15,disabled?GRAY:active(k,c)?bg:WHITE);
            if(hover&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT))c.execute(k);
            x+=width+3;
        }
        if(rail){
            // The dial tracks the existing world-space light angle.
            for(int i=0;i<24;i++){
                float q=i*PI/12;
                DrawCircle(879+36*sinf(q),107-36*cosf(q),i%3?1:2,LIGHTGRAY);
            }
            DrawCircle(879+36*sinf(c.light),107-36*cosf(c.light),5,lime);
            int degree=(int(c.light*RAD2DEG)%360+360)%360;
            auto value=TextFormat("%i°",degree);
            ui::text(value,879-ui::length(value,15)/2,98,15,lime);
            ui::text("左右调灯",851,155,14,RAYWHITE);
        }
    }
};
}
