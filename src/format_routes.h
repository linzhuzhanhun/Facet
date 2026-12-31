#pragma once
#include "format_menu.h"
#include "gcode/view.h"
#include "static3d/view.h"
#include "web3d/view.h"
#include "svg/view.h"
#include "raster/view.h"
#include "dxf/view.h"
#include "cad/view.h"
#include "abc/view.h"
#include "usd/view.h"

namespace shell {
// Non-owning snapshot. No document pointers are retained by the menu.
struct FormatViews {
    const dxf::View* drawing;
    const raster::View* picture;
    const svg::View* vectorArt;
    const gcode::Path* toolpath;
    const gcode::Preview& preview;
    const static3d::Data* geometry;
    const web3d::View* web;
    const cad::View* solid;
    const abc::View* cache;
    const usd::View* stage;
    void draw(Menu& menu,const Layout& layout,const Controls& controls,Color bg,
              bool measuring,bool clean,actions::Binding& pending)const{
        shell::FormatMenu bar{menu,controls};
        auto p=GetMousePosition();
        bool popup=!measuring&&clean&&!vectorArt&&!stage&&!cache;
        if(drawing)popup&=!drawing->measure&&!drawing->details&&p.x<720;
        if(toolpath)popup&=!preview.details;
        if(picture){
            auto& v=*picture;
            popup&=!v.histogram.dragging&&!v.histogram.open&&
                (fabsf(p.x-v.center.x)>v.zoom*v.pic.width*v.tiles.n*.5f+2||
                 fabsf(p.y-v.center.y)>v.zoom*v.pic.height*v.tiles.n*.5f+2);
        }
        if(web)popup&=!controls.uv&&p.x<690;
#ifdef FACET_OCCT
        if(solid)popup&=!solid->measuring&&p.x<690;
#endif
        if(bar.begin(layout,popup,pending)){
            using shell::Tools;
            if(drawing){
                bar.key(KEY_F,"适配 F");bar.key(KEY_A,"图层全显 A");
                bar.key(KEY_M,"测距 M",drawing->measure,Tools);
                bar.key(KEY_I,"详情 I",drawing->details,Tools);
            }else if(picture){
                bar.key(KEY_F,"适配 F");bar.key(KEY_SPACE,"原大 Space");
                bar.key(KEY_P,"平铺 P",picture->tiles.n>1);
                bar.key(KEY_B,"边界 B",picture->tiles.borders);
                auto hist=actions::histogram;hist.label="直方图 F4";
                bar.add(hist,picture->histogram.open,Tools);
            }else if(vectorArt)bar.key(KEY_F,"适配 F");
            else{
                bar.view(Command::Focus);
                if(toolpath){
                    bar.add(actions::deposit,preview.s.deposit);bar.add(actions::travel,preview.s.travel);
                    bar.key(KEY_A,"全部层 A");bar.key(KEY_HOME,"首层 Home");
                    if(!toolpath->issues.empty())bar.add(actions::issues,preview.details,Tools);
                }
                if(geometry){
                    if(geometry->colored)bar.view(Command::Vertex);
                    if(geometry->triangles.empty()){
                        bar.key(KEY_EQUAL,"增大点 =");bar.key(KEY_MINUS,"减小点 -");
                    }else{
                        bar.view(Command::Wire);
                        if(static3d::isPrint(*geometry))bar.view(Command::Human);
                        bar.add(actions::measure,measuring,Tools);
                    }
                }
                if(web){
                    bar.view(Command::Wire);bar.view(Command::Human);
                    bar.key(KEY_TAB,"形状列表 Tab",web->panel);
                    bar.key(KEY_A,"全显 A");
                    if(web->state.selected>=0)bar.key(KEY_X,"选件显隐 X",false,Tools);
                }
                if(web||(geometry&&!geometry->triangles.empty()))
                    Menu::overlays(controls,controls.statistics,[&](actions::Binding b,bool on){bar.add(b,on);});
#ifdef FACET_OCCT
                if(solid){
                    bar.view(Command::Wire);bar.key(KEY_V,"颜色 V",solid->colors);
                    bar.key(KEY_A,"全显 A");bar.key(KEY_M,"测距 M",solid->measuring,Tools);
                    bar.key(KEY_C,"剖切 C",false,Tools);
                }
#endif
#ifdef FACET_ALEMBIC
                if(cache){
                    bar.view(Command::Wire);
                    if(!cache->frame.points.empty())bar.key(KEY_P,"点云 P",cache->showPoints);
                    if(!cache->frame.strands.empty())bar.key(KEY_C,"曲线 C",cache->showCurves);
                    if(cache->archive.times.size()>1)bar.key(KEY_SPACE,"播放 / 暂停 Space",cache->play,Tools);
                }
#endif
#ifdef FACET_OPENUSD
                if(stage){
                    bar.view(Command::Wire);
                    if(!stage->active->points.empty())bar.key(KEY_P,"点云 P",stage->showPoints);
                    if(!stage->active->strands.empty())bar.key(KEY_C,"曲线 C",stage->showCurves);
                }
#endif
            }
            bar.open(bg);
        }
    }
};
}
