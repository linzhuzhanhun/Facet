#pragma once
#include "seams.h"
namespace raster {
inline const char *tileLabel=zh::add("P 平铺 %i×%i"),
    *tileHint=zh::add("B 边线   J/K 定位   差异仅供参考"),
    *seamRule=zh::add("%s 绝对差 · 框选限起始单元"),
    *edgeX=zh::add("左右"),*edgeY=zh::add("上下"),
    *edgeNA=zh::add("无有效对边"),*edgeBusy=zh::add("正在统计对边"),
    *edgeFormat=zh::add("%s  均 %.4g  峰 %.4g  %c %c=%i   %u 像素带均 %.4g   非有限 %u");
struct TileView {
    Seams stats;
    int n=1,focus=-1;
    bool borders=false;
    void overlay(const Picture& p,Rectangle dst) const {
        float w=dst.width/n,h=dst.height/n;
        if(borders) for(int i=0;i<=n;++i) {
            DrawLineV({dst.x+i*w,dst.y},{dst.x+i*w,dst.y+dst.height},ORANGE);
            DrawLineV({dst.x,dst.y+i*h},{dst.x+dst.width,dst.y+i*h},ORANGE);
        }
        if(focus>=0) {
            float f=stats.axis[focus].edge.line+.5f;
            int x=int(dst.x+(focus?w*f/p.width:w)),y=int(dst.y+(focus?h:h*f/p.height));
            DrawCircleLines(x,y,9,BLACK);DrawCircleLines(x,y,8,YELLOW);
        }
    }
    void footer(const Picture& p) const {
        auto name=stats.reader.gray?"Y":p.components==1?"R":p.components==2?"RG":"RGB";
        if(stats.mode==5) name=stats.reader.gray?"YA":"RGBA";
        else if(stats.mode>0 && (!stats.reader.gray || stats.mode==4)) name=TextFormat("%c","RGBA"[stats.mode-1]);
        ui::text(TextFormat(seamRule,name),660,555,14,LIGHTGRAY,295);
        ui::text(tileHint,660,579,14,ui::accent,295);
        for(int i=0;i<2;++i) {
            auto& t=stats.axis[i];
            auto& e=t.edge;
            auto title=i?edgeY:edgeX;
            auto label=!stats.ready(p)?edgeBusy:!e.finite?TextFormat("%s  %s  %u",title,edgeNA,t.band.invalid):
                TextFormat(edgeFormat,title,e.mean(),e.peak,stats.reader.gray && !e.channel?'Y':"RGBA"[e.channel],
                    i?'X':'Y',int(e.line)+(i?p.originX:p.originY),t.depth,t.band.mean(),t.band.invalid);
            ui::text(label,18,555+i*23,15,focus==i?YELLOW:RAYWHITE,638);
        }
    }
};
}
