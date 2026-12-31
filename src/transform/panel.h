#pragma once
#include "editor.h"
#include "../ui.h"
namespace placement {
inline const char *title=zh::add("整体变换 · 仅预览"),
    *status=zh::add("仅预览 · 暂停缩略图"),
    *normalLabel=zh::add("面法线"),
    *tips=zh::add("G 移动    R 旋转    S 缩放    N 变换栏    Shift+N 法线    Ctrl+Z 撤销"),
    *rowName[]={zh::add("位置偏移 · 世界轴 / 原单位"),zh::add("旋转 · XYZ 欧拉角 / 度"),zh::add("缩放 · 模型局部轴 / 倍")},
    *pivot=zh::add("枢轴为原包围盒中心   +Y 朝上"),
    *unit=zh::add("1 原单位 = %.6g 米"),*unknown=zh::add("原单位与米的换算未知"),
    *extent=zh::add("变换后包围盒 · 原单位"),
    *reset=zh::add("重置全部"),*back=zh::add("撤销"),
    *note=zh::add("点击数值键入绝对值"),
    *rig=zh::add("静态网格 · 不编辑骨骼或动画"),
    *live=zh::add("鼠标预览"),*field=zh::add("键入新值"),
    *confirm=zh::add("回车或左键确认    Esc 或右键取消"),
    *invalid=zh::add("数值无效或超限"),*needAxis=zh::add("输入位移请先指定轴"),
    *viewAxis=zh::add("视图轴"),*plane=zh::add("视平面"),*all=zh::add("等比"),
    *limit=zh::add("仅正缩放 0.001 至 100"),
    *axisHint=zh::add("X/Y/Z 约束   再按解除"),
    *turnHint=zh::add("世界轴增量 / 度"),*moveHint=zh::add("世界偏移 / 原单位");
inline void overlay(const Editor& e,const Scene& s,const View& v,const Controls& ctl,bool hints=true) {
    if(e.panel && !ctl.maps && !ctl.inspect && !ctl.uv) {
        DrawRectangle(646,58,300,445,{29,34,41,253});
        auto text=[](int y,const char* label,Color c=RAYWHITE) {ui::text(label,655,y,16,c,281);};
        text(66,title,ui::accent);text(90,pivot,LIGHTGRAY);
        for(int i=0;i<3;++i) {
            text(110+68*i,rowName[i],LIGHTGRAY);
            auto& values=i==0?e.shown.position:i==1?e.shown.degrees:e.shown.scale;
            for(int j=0;j<3;++j) {
                bool on=e.op==Op(i+1) && (e.constraint<0 || e.constraint==j);
                int x=654+96*j,y=132+68*i;
                DrawRectangle(x,y,92,31,on?ui::accent:ui::background);
                std::string cell=TextFormat("%c %.6g",'X'+j,values[j]);
                int size=14;
                while(size>10 && ui::length(cell,size)>86) --size;
                ui::text(cell,x+4,y+7,size,on?BLACK:RAYWHITE,86);
            }
        }
        text(313,s.metersPerUnit?TextFormat(unit,*s.metersPerUnit):unknown);
        auto& b=v.bounds;
        text(338,extent,ui::accent);
        text(360,TextFormat("X %.5g   Y %.5g   Z %.5g",b.hi.x-b.lo.x,b.height(),b.hi.z-b.lo.z));
        text(383,note,LIGHTGRAY);
        DrawRectangle(654,409,138,32,ui::background);
        DrawRectangle(798,409,144,32,ui::background);
        ui::text(reset,683,416,16,RAYWHITE);
        ui::text(back,852,416,16,e.history.undo.empty()?GRAY:RAYWHITE);
        text(449,limit,LIGHTGRAY);text(474,rig,ORANGE);
    }
    if(!hints&&!e.panel&&e.op==Idle&&!e.changed())return;
    DrawRectangle(0,560,760,40,ui::panel);
    ui::text(tips,17,570,16,LIGHTGRAY,730);
    if(e.op!=Idle || e.changed()) {
        DrawRectangle(681,507,279,46,ui::background);
        ui::text(status,685,518,15,ORANGE,270);
    }
    if(e.op!=Idle) {
        DrawRectangle(10,399,620,100,ui::panel);
        const char* action=e.absolute?rowName[e.op-1]:e.op==Move?moveHint:e.op==Turn?turnHint:limit;
        const char* axisLabel=e.constraint<0?(e.op==Move?plane:e.op==Turn?viewAxis:all):
            (e.constraint==0?"X":e.constraint==1?"Y":"Z");
        ui::text(TextFormat("%s   %s   %s",action,axisLabel,e.number.empty()?(e.absolute?field:live):e.number.c_str()),22,410,17,ui::accent,600);
        bool need=e.op==Move && e.constraint<0 && !e.number.empty();
        bool emptyField=e.absolute && e.number.empty();
        ui::text(emptyField?confirm:e.invalid?(need?needAxis:invalid):e.absolute?field:axisHint,22,440,16,
                 e.invalid && !emptyField?ORANGE:LIGHTGRAY);
        ui::text(emptyField?note:confirm,22,468,16,RAYWHITE);
    }
}
}
