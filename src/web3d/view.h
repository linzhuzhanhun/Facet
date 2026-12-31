#pragma once
#include "inspect.h"
#include "../static3d/view.h"
namespace web3d {
inline bool accepts(const std::string& ext) {
    return ext==".x3d" || ext==".wrl" || ext==".vrml";
}
inline const char* errors[]={
    zh::add("Web3D 语法、数值或字段无效"),zh::add("不支持此节点或字段，禁止外部资源、脚本和实体"),
    zh::add("文件大小、层级、复用或几何复杂度超限"),zh::add("DEF 或 USE 重复、循环、未定义或类型不符"),
    zh::add("坐标、颜色、法线或 UV 索引不匹配"),zh::add("缺少网格，或面退化、自交、不共面、超过 128 个角点"),
    zh::add("此版本缺少 Expat，无法打开 X3D XML"),zh::add("基本体半径、高度和各边长度必须大于零")};
inline const char* message(const std::exception& e) {
    auto p=dynamic_cast<const Error*>(&e);
    return errors[p?int(p->issue):0];
}
inline const char *stats=zh::add("%s   形状 %u   可见 %i   三角面 %i   每单位 %.6g 米   +Y 朝上"),
    *sizeText=zh::add("世界尺寸  %.5g × %.5g × %.5g 米"),
    *guide=zh::add("左键选面   U 单件 UV   V 颜色   N 法线色   Z 线框   F 聚焦   Tab 列表"),
    *choose=zh::add("点击模型或右侧形状查看详情"),*chooseUV=zh::add("请从列表选择一个可见形状"),
    *overlap=zh::add("UV 重叠或共边，请在模型中选面"),*listTitle=zh::add("形状实例"),
    *on=zh::add("显"),*off=zh::add("隐"),*soloText=zh::add("隔离"),*leave=zh::add("退出"),
    *all=zh::add("全显"),*prev=zh::add("上页"),*nextPage=zh::add("下页"),
    *numbers=zh::add("顶点 %i   三角面 %i"),*mirrored=zh::add("镜像"),*ordinary=zh::add("正向"),
    *repeat=zh::add("复用"),*source=zh::add("首个"),*vertexCol=zh::add("顶点色"),*faceCol=zh::add("面色"),
    *materialCol=zh::add("材质色"),*defaultCol=zh::add("默认色"),*generatedN=zh::add("生成法线"),
    *sourceN=zh::add("源法线"),*missingN=zh::add("无法线"),*faceText=zh::add("选中三角面 %i"),
    *uvText=zh::add("单件 UV    方框为 0 到 1"),*keys=zh::add("F7 人比   上下选件   X 显隐   / 隔离或退出   A 全显   中键旋转   Shift 中键平移   滚轮缩放"),
    *hiddenText=zh::add("当前形状已隐藏"),*emptyText=zh::add("没有可见形状，按 A 全显");
struct View {
    Model m;
    Inspection state;
    static constexpr int rows=12,left=728;
    bool panel=true;
    int page=0;
    View(const std::string& path,bool xml):m(load(path,xml)),state(m) {}
    int count() const {return int(m.instances.size());}
    void chooseRow(int i) {
        if(state.solo>=0) state.solo=i;
        state.select(i);
        page=i/rows;
    }
    void poll(const Controls& c) {
        if(actions::formatKey(KEY_TAB)) panel=!panel;
        int delta=int(IsKeyPressed(KEY_DOWN))-int(IsKeyPressed(KEY_UP));
        if(delta) chooseRow(std::clamp(state.selected+delta,0,count()-1));
        if(actions::formatKey(KEY_X) && state.selected>=0) state.toggle(state.selected);
        if(IsKeyPressed(KEY_SLASH)) state.isolate();
        if(actions::formatKey(KEY_A)) state.restore();
        auto mouse=GetMousePosition();
        int x=int(mouse.x),y=int(mouse.y);
        bool click=actions::canvasClick();
        if(click && panel && x>=left && y>=72 && y<526) {
            if(y>=106 && y<106+rows*27) {
                int i=page*rows+(y-106)/27;
                if(i<count()) {
                    if(x<left+39) state.toggle(i);
                    else chooseRow(i);
                }
            } else if(y>=436 && y<472) {
                page=std::clamp(page+(x<left+116?-1:1),0,(count()-1)/rows);
            } else if(y>=477 && y<519) {
                if(x<left+116) state.isolate();
                else state.restore();
            }
        } else if(click && !c.uv && y>=72 && y<526) {
            Ray ray=GetScreenToWorldRay(mouse,c.camera());
            auto o=ray.position,d=ray.direction;
            double forward=-Vector3DotProduct(c.direction(),d);
            state.pick(m,{o.x,o.y,o.z},{d.x,d.y,d.z},rlGetCullDistanceNear()/forward,rlGetCullDistanceFar()/forward);
            if(state.selected>=0) page=state.selected/rows;
        }
        if(c.uv && state.selected<0) {
            for(int i=0;i<count();++i) if(state.visible(i) && m.instances[i].uv) {
                chooseRow(i);
                break;
            }
        }
    }
    void drawUV() {
        int id=state.selected;
        if(id<0 || !state.visible(id) || !m.instances[id].uv) {
            ui::text(id<0?chooseUV:!state.visible(id)?hiddenText:zh::noUV,32,120,18,ORANGE);
            return;
        }
        auto& part=m.instances[id];
        double lo=0,hi=1;
        for(size_t i=part.beginCorner;i<part.endCorner;++i)
            for(double x:m.corners[i].uv) {lo=std::min(lo,x);hi=std::max(hi,x);}
        double s=388/(hi-lo),x0=(panel?left:960)/2-194;
        auto point=[&](double x,double y) {
            return Vector2{float(x0+(x-lo)*s),float(504-(y-lo)*s)};
        };
        auto mouse=GetMousePosition();
        if(actions::canvasClick() && mouse.x>=x0 && mouse.x<=x0+388 && mouse.y>=116 && mouse.y<=504)
            state.pickUV(m,{lo+(mouse.x-x0)/s,lo+(504-mouse.y)/s});
        auto a=point(0,1),b=point(1,0);
        DrawRectangleLinesEx({a.x,a.y,b.x-a.x,b.y-a.y},2,GRAY);
        auto triangle=[&](size_t i) {
            for(int j:{0,1,1,2,2,0}) {
                auto u=m.corners[m.mesh.triangles[i][j]].uv;
                auto p=point(u[0],u[1]);
                rlVertex2f(p.x,p.y);
            }
        };
        rlBegin(RL_LINES);
        rlColor4ub(112,217,238,255);
        for(size_t i=part.first;i<part.end;++i) triangle(i);
        if(state.triangle>=0) {
            rlColor4ub(255,156,35,255);
            triangle(state.triangle);
        }
        rlEnd();
        ui::text(state.ambiguous?overlap:uvText,16,82,16,state.ambiguous?ORANGE:ui::accent);
    }
    // Keep the shared camera and rlgl batch path. Ranges avoid copying filtered meshes.
    void drawModel(const Controls& c) const {
        BeginMode3D(c.camera());
        rlDrawRenderBatchActive();
        rlDisableBackfaceCulling();
        rlBegin(c.wire?RL_LINES:RL_TRIANGLES);
        for(int id=0;id<count();++id) if(state.visible(id)) {
            auto& part=m.instances[id];
            for(size_t j=part.first;j<part.end;++j) {
                auto t=m.mesh.triangles[j];
                Vector3 p[3];
                for(int k=0;k<3;++k) {
                    auto v=state.world(m.mesh.vertices[t[k]].p);
                    p[k]={float(v[0]),float(v[1]),float(v[2])};
                }
                auto n=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(p[1],p[0]),Vector3Subtract(p[2],p[0])));
                float light=.35f+.65f*std::abs(Vector3DotProduct(n,{.36f,.8f,.46f}));
                auto emit=[&](int k) {
                    auto& a=m.corners[t[k]];
                    auto color=a.color;
                    if(c.normals) {
                        for(int l=0;l<3;++l) color[l]=a.hasNormal?uint8_t(127*(1+a.normal[l])):145;
                    } else if(!c.vertex) color={uint8_t(160*light),uint8_t(203*light),uint8_t(222*light),255};
                    if(state.triangle==int(j)) color={255,110,32,255};
                    else if(state.selected==id) {
                        color[0]=(color[0]+255)/2;
                        color[1]=(color[1]+205)/2;
                        color[2]/=2;
                    }
                    rlColor4ub(color[0],color[1],color[2],255);
                    rlVertex3f(p[k].x,p[k].y,p[k].z);
                };
                for(int k=0;k<3;++k) {emit(k);if(c.wire) emit((k+1)%3);}
            }
        }
        rlEnd();
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
        EndMode3D();
    }
    void list() const {
        DrawRectangle(left,72,960-left,454,ui::panel);
        ui::text(TextFormat("%s   %i / %i",listTitle,page+1,(count()+rows-1)/rows),left+10,78,17,ui::accent);
        for(int r=0;r<rows;++r) {
            int i=page*rows+r,y=106+r*27;
            if(i>=count()) break;
            auto& p=m.instances[i];
            if(state.selected==i) DrawRectangle(left,y,232,26,{77,65,44,255});
            ui::text(state.visible(i)?on:off,left+10,y+3,16,state.visible(i)?ui::accent:GRAY);
            ui::text(TextFormat("%i %s%s",i+1,p.occurrence>1?"* ":"",(p.name.empty()?p.type:p.name).c_str()),
                     left+40,y+3,16,i==state.selected?ORANGE:state.visible(i)?RAYWHITE:GRAY,186);
        }
        auto button=[](int x,int y,const char* label,Color color) {
            DrawRectangle(x,y,101,32,{49,56,66,255});
            ui::text(label,x+31,y+5,16,color);
        };
        button(left+10,438,prev,page?RAYWHITE:GRAY);
        button(left+120,438,nextPage,(page+1)*rows<count()?RAYWHITE:GRAY);
        button(left+10,481,state.solo>=0?leave:soloText,state.solo>=0?ORANGE:ui::accent);
        button(left+120,481,all,ui::accent);
    }
    void draw(Controls c,static3d::Cloud&) {
        poll(c);
        if(c.uv) drawUV(); else drawModel(c);
        if(panel) list();
        DrawRectangle(0,0,960,72,ui::panel);
        DrawRectangle(0,526,960,74,ui::panel);
        int visible=0;
        for(int i=0;i<count();++i) visible+=state.visible(i);
        auto& d=m.mesh;
        if(state.selected<0) {
            if(c.statistics)ui::text(TextFormat(stats,d.format,m.shapes,visible,int(d.triangles.size()),m.meters),16,9,18,ui::accent);
            auto span=[&](int k){return (d.high[k]-d.low[k])*m.meters;};
            if(c.statistics)ui::text(TextFormat(sizeText,span(0),span(1),span(2)),16,40,16,LIGHTGRAY);
            ui::text(visible?choose:emptyText,480,40,16,LIGHTGRAY);
        } else {
            auto& p=m.instances[state.selected];
            auto span=[&](int k){return (p.high[k]-p.low[k])*m.meters;};
            ui::text(TextFormat("#%i %s %s",state.selected+1,p.type.c_str(),p.name.c_str()),16,9,18,ORANGE,290);
            if(c.statistics)ui::text(TextFormat(numbers,int(p.vertices),int(p.end-p.first)),315,9,16,RAYWHITE,240);
            ui::text(TextFormat("%s %u   %s   %s   %s",p.occurrence>1?repeat:source,p.occurrence,
                p.mirrored?mirrored:ordinary,p.colors?(p.perVertex?vertexCol:faceCol):(p.material?materialCol:defaultCol),
                p.generated?generatedN:p.normals?sourceN:missingN),560,9,16,ui::accent,396);
            if(c.statistics)ui::text(TextFormat(sizeText,span(0),span(1),span(2)),16,40,16,LIGHTGRAY,530);
            if(!state.visible(state.selected)) ui::text(hiddenText,560,40,16,ORANGE);
            else if(state.triangle>=0) ui::text(TextFormat(faceText,state.triangle-int(p.first)+1),560,40,16,ORANGE);
            ui::text(TextFormat("%s %i/%i",state.solo>=0?soloText:on,visible,count()),812,40,16,ui::accent);
        }
        ui::text(guide,16,537,17,RAYWHITE);
        ui::text(keys,16,568,16,LIGHTGRAY);
    }
};
}
