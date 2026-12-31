#pragma once
#include "../commands.h"
#include "histogram.h"

namespace raster {
inline const char *histToggle=zh::add(actions::histogram.label),*histHeader=zh::add("解码统计   层 %u   面 %s   M%u"),
    *histExtent=zh::add("最小 %.6g    最大 %.6g"),*histMean=zh::add("均值 %.7g    有限 %u"),
    *histAxis=zh::add("线性 %g 至 %g    峰值 %u"),
    *histEnds=zh::add("%g 和 %g 端点占全部像素"),
    *histTail=zh::add("负值 %u    大于 1  %u"),*histEmpty=zh::add("无有限值"),
    *histPoint=zh::add("位置 (%i, %i)   %.9g"),*histWait=zh::add("统计中  %u%%"),

    *histScan=zh::add("正在查找 · C 取消"),
    *histLabels[]={zh::add("最小"),zh::add("最大"),zh::add("负值"),">1",zh::add("非有限")};

inline const char *regionHelp=zh::add("右键框选   R 切换   X 清框   C 清定位"),
    *regionLine=zh::add("%s  (%i,%i) 至 (%i,%i)  共 %u 像素"),
    *regionFull=zh::add("整图"),*regionPart=zh::add("选区"),*regionDrag=zh::add("框选中"),
    *regionAlpha=zh::add("透明 %u   部分 %u   不透明 %u   其他 %u   透明处非零颜色 %u"),
    *regionNoAlpha=zh::add("无源 Alpha");

struct HistogramView {
    Histogram h;
    Region box;
    unsigned ax=0,ay=0;
    int tx=0,ty=0;
    bool dragging=false,active=false;
    void refresh(const Picture& p) {
        auto c=h.selected;
        h.init(p,active?box:Region{});
        if(h.available(p,c)) h.selected=c;
    }
    bool open=false,focused=false;
    Vector2 saved{};
    float scale=1;
    void clear(Vector2& center,float& zoom) {
        if(tracking) {center=saved;zoom=scale;tracking=false;}
        focused=false;h.clear();
    }
    void reset(Vector2& center,float& zoom) {
        clear(center,zoom);h=Histogram{};box={};active=dragging=false;
    }
    bool update(const Picture& p,Vector2& center,float& zoom,Vector2 m,int n) {
        bool panel=open && m.x>=636 && m.y>=98 && m.y<505;
        float left=center.x-p.width*zoom*n*.5f,top=center.y-p.height*zoom*n*.5f;
        bool begin=!panel && m.x>=0 && m.x<960 && m.y>=91 && m.y<513 &&
            m.x>=left && m.y>=top && m.x<left+p.width*zoom*n && m.y<top+p.height*zoom*n &&
            IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
        if(begin || dragging) {
            if(begin) {
                tx=std::min(n-1,int((m.x-left)/(p.width*zoom)));
                ty=std::min(n-1,int((m.y-top)/(p.height*zoom)));
            }
            left+=tx*p.width*zoom;top+=ty*p.height*zoom;
            unsigned x=Region::pixel(m.x,left,zoom,p.width),y=Region::pixel(m.y,top,zoom,p.height);
            if(begin) {
                ax=x;ay=y;dragging=true;
                tracking=focused=false;h.clear();
            }
            box=Region::drag(ax,ay,x,y);
            if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) return true;
            dragging=false;active=open=true;refresh(p);
        }
        bool click=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        if(actions::pressed(actions::histogram) || (click && m.x>=850 && m.y<40)) {
            open=!open;clear(center,zoom);
        }
        if(!open) return false;
        if(!h.total) h.init(p);
        if(box.w && (IsKeyPressed(KEY_X) || IsKeyPressed(KEY_R))) {
            clear(center,zoom);
            if(IsKeyPressed(KEY_X)) box={};
            active=box.w && !active;
            refresh(p);
        }
        if(IsKeyPressed(KEY_C)) clear(center,zoom);
        if(click && m.x>=648 && m.x<938) {
            if(m.y>=129 && m.y<155) {
                unsigned c=unsigned(m.x-648)/73;
                if(h.available(p,c)) {clear(center,zoom);h.selected=c;}
            }
            if(m.y>=399 && m.y<427 && !h.busy()) {
                auto kind=Histogram::Target(unsigned(m.x-648)/58);
                if(h.channels[h.selected].first[kind]!=Histogram::none) {
                    if(kind!=h.target) clear(center,zoom);
                    h.locate(kind);focused=false;
                    // Keep the pre-search camera across successive matches.
                    if(!tracking) {saved=center;scale=zoom;tracking=true;}
                }
            }
        }
        h.step(p);
        if(h.hit!=Histogram::none && !h.busy() && !focused) {
            zoom=std::max(zoom,12.f);
            center={315+(p.width*(n*.5f-tx)-float(h.index(p,h.hit)%p.width)-.5f)*zoom,
                    302+(p.height*(n*.5f-ty)-float(h.index(p,h.hit)/p.width)-.5f)*zoom};
            focused=true;
        }
        return m.x>=636 && m.y>=98 && m.y<505;
    }
    bool tracking=false;
    void footer(const Picture& p) const {
        auto r=dragging?box:h.area;
        int x=int(r.x)+p.originX,y=int(r.y)+p.originY;
        ui::text(TextFormat(regionLine,dragging?regionDrag:active?regionPart:regionFull,
            x,y,x+int(r.w)-1,y+int(r.h)-1,r.w*r.h),18,556,15,ui::accent,915);
        if(dragging || h.done<h.total) return;
        auto& a=h.channels[3];
        ui::text(p.alpha?TextFormat(regionAlpha,a.left,h.partial,a.right,
            h.total-a.left-a.right-h.partial,h.hidden):regionNoAlpha,18,578,15,RAYWHITE,925);
    }
    void draw(const Picture& p,Rectangle dst,float zoom) const {
        ui::text(histToggle,850,12,16,open?ORANGE:ui::accent);
        if(dragging || (active && open)) {
            BeginScissorMode(0,91,960,422);
            Rectangle rect{dst.x+box.x*zoom,dst.y+box.y*zoom,box.w*zoom,box.h*zoom};
            DrawRectangleLinesEx(rect,std::min(2.f,zoom*.5f),YELLOW);
            EndScissorMode();
        }
        if(!open || dragging) return;
        if(focused) {
            float x=dst.x+(float(h.index(p,h.hit)%p.width)+.5f)*zoom,y=dst.y+(float(h.index(p,h.hit)/p.width)+.5f)*zoom;
            BeginScissorMode(0,91,960,422);
            DrawCircleLines(int(x),int(y),9,BLACK);DrawCircleLines(int(x),int(y),8,YELLOW);
            EndScissorMode();
        }
        DrawRectangle(636,98,318,407,ui::panel);
        auto text=[](int y,const char* s,Color c=RAYWHITE){ui::text(s,648,y,15,c,298);};
        const char* axes[]={"+X","-X","+Y","-Y","+Z","-Z"};
        text(105,TextFormat(histHeader,p.layer,p.faces==6?axes[p.face]:"-",p.level),ui::accent);
        for(unsigned c=0;c<4;++c) if(h.available(p,c)) {
            int x=648+73*c;
            DrawRectangle(x,129,70,26,c==h.selected?ui::accent:ui::background);
            ui::text(h.gray && !c?"Y":TextFormat("%c","RGBA"[c]),x+27,134,15,c==h.selected?BLACK:WHITE);
        }
        if(h.done<h.total) {text(175,TextFormat(histWait,unsigned(100ull*h.done/h.total)));return;}
        const auto& s=h.channels[h.selected];
        unsigned peak=*std::max_element(s.bins.begin(),s.bins.end());
        DrawRectangle(649,161,288,69,ui::background);
        for(int i=0;i<256;++i) if(s.bins[i]) {
            int n=std::max(1,int(66ull*s.bins[i]/peak));
            DrawRectangle(665+i,229-n,1,n,ui::accent);
        }
        text(233,TextFormat(histAxis,h.lo,h.hi,peak));
        if(s.finite) {
            text(255,TextFormat(histExtent,s.min,s.max));
            text(277,TextFormat(histMean,s.mean(),s.finite));
        } else text(255,histEmpty);
        text(300,TextFormat(histEnds,h.lo,h.hi));
        text(321,TextFormat("%u (%.3f%%)   /   %u (%.3f%%)",s.left,100.*s.left/h.total,s.right,100.*s.right/h.total));
        if(h.hi==1) {
            text(345,TextFormat(histTail,s.negative,s.above));
            text(368,TextFormat("NaN %u   +Inf %u   -Inf %u",s.nan,s.plus,s.minus));
        }
        for(int k=0;k<Histogram::Count;++k) {
            int x=648+k*58;
            DrawRectangle(x,399,55,28,ui::background);
            ui::text(histLabels[k],x+6,405,14,s.first[k]==Histogram::none?GRAY:
                     h.hit!=Histogram::none && h.target==k?ORANGE:RAYWHITE);
        }
        if(focused) text(437,TextFormat(histPoint,int(h.index(p,h.hit)%p.width)+p.originX,
            int(h.index(p,h.hit)/p.width)+p.originY,h.values(p,h.hit)[h.selected]),YELLOW);
        text(472,h.busy()?histScan:regionHelp);
    }
};
}
