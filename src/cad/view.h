#pragma once
#include "navigation.h"
#include "section.h"
#include "../ui.h"
#include <rlgl.h>
#include <memory>

namespace cad {
inline const char* errors[]={
    zh::add("此版本未启用 STEP / IGES，请使用启用 OCCT 的版本"),
    zh::add("无法读取 STEP / IGES 文件，请检查格式及路径"),
    zh::add("CAD 文件、装配或网格超出预览上限"),
    zh::add("CAD 转换失败或没有可预览的曲面"),
    zh::add("CAD 三角化失败，未显示不完整的曲面"),
    zh::add("不支持外部参照，请使用自包含 STEP 文件")
};
#ifdef FACET_OCCT
inline Model readModel(const std::string& file) {return load(file);}
#else
inline Model readModel(const std::string&) {throw Error(Problem::Disabled);}
#endif
inline const char *title=zh::add("%s   实例 %i / %i   零件定义 %i   实体 %i   面 %i   三角面 %i"),
    *unit=zh::add("源单位 %s    整体尺寸 %.7g x %.7g x %.7g mm"),
    *bounds=zh::add("整体 mm    X %.7g ~ %.7g    Y %.7g ~ %.7g    Z %.7g ~ %.7g"),
    *warning=zh::add("转换结果可能不完整，请检查根对象、退化面或名称"),
    *tree=zh::add("装配    方框显隐"), *single=zh::add("对象列表    方框显隐"),
    *pages=zh::add("PgUp / PgDn 翻页"),
    *sizeText=zh::add("所选世界尺寸 %.7g x %.7g x %.7g mm"),
    *selectHint=zh::add("点击零件或名称    S 隔离    A 全显    M 测距    V 颜色    Z 线框"),
    *cutHelp=zh::add("C 剖切 X / Y / Z / 关    [ ] 移动    R 反向"),
    *cutStatus=zh::add("保留 %c %s %.7g mm    青色为网格交线，近似且未封口"),
    *first=zh::add("测距    左键选择第一个网格点    右键清除    M 退出"),
    *second=zh::add("测距    请选择第二点    右键清除    M 退出"),
    *accuracy=zh::add("网格近似测距    弦偏差目标 %.4g mm，非误差上限    右键清除    M 退出"),
    *reading=zh::add("距离 %.7g mm    ΔX %.7g    ΔY %.7g    ΔZ %.7g"),
    *isolated=zh::add("已隔离    A 全显"), *miss=zh::add("未命中可见表面"),
    *note=zh::add("仅预览曲面，不显示 PMI、材质和复杂样式"),
    *partName=zh::add("定义    %s"),
    *meta=zh::add("1 正    3 右    7 顶    5 切换"),
    *focusHint=zh::add("F 选中聚焦    Home 整体"),
    *projectionNames[]={zh::add("透视"),zh::add("正交")},
    *axisNames[]={zh::add("自由"),zh::add("正视"),zh::add("右视"),zh::add("顶视")};
inline Scene glyphs(const Model& m) {
    Scene s;
    for (auto& n:m.nodes) {
        s.hierarchy.push_back(n.label);
        s.hierarchy.push_back(n.definition);
    }
    return s;
}
struct View {
    Model m;
    ui::Labels labels;
    int selected=-1,offset=0;
    static constexpr int rows=16;
    bool colors=true,measuring=false,solo=false,missed=false;
    Frame frame;
    Navigation nav;
    Measure ruler;
    Plane plane;
    mutable Section section;
    int percent=50;
    static constexpr float shift=132.f; // half the sidebar width

    explicit View(const std::string& file):m(readModel(file)),labels(glyphs(m)),frame(m) {
        if (!labels.font.texture.id) throw Error(Problem::Read);
    }
    bool highlighted(int i) const {
        return selected>=0 && i>=selected && i<m.nodes[selected].end;
    }
    Vector3 normalized(Vec v) const {
        auto q=diff(v,frame.center);
        return {float(q[0]/frame.span),float(q[1]/frame.span),float(q[2]/frame.span)};
    }
    Hit click(const Camera3D& camera,int x,int y) const {
        // Construct the picking ray at the pixel centre in double
        // precision. The projection is shifted left by half the sidebar.
        auto unitVector=[](Vec v) {
            double len=std::sqrt(dot(v,v));
            return Vec{v[0]/len,v[1]/len,v[2]/len};
        };
        Vec pos{camera.position.x,camera.position.y,camera.position.z};
        Vec target{camera.target.x,camera.target.y,camera.target.z};
        auto forward=unitVector(diff(target,pos));
        auto right=unitVector(cross(forward,{camera.up.x,camera.up.y,camera.up.z}));
        auto up=cross(right,forward);
        bool parallel=camera.projection==CAMERA_ORTHOGRAPHIC;
        double pixel=parallel?camera.fovy/600.:std::tan(camera.fovy*std::acos(-1.)/360.)/300.;
        auto delta=advance(advance(Vec{},right,(x+.5+shift-480)*pixel),up,(300-y-.5)*pixel);
        if (parallel) pos=advance(pos,delta,1);
        else forward=advance(forward,delta,1);
        return pick(m,{advance(frame.center,pos,frame.span),forward,
                       frame.span*rlGetCullDistanceNear(),frame.span*rlGetCullDistanceFar()},plane);
    }
    void clear() {ruler.count=0; missed=false;}
    void poll(Controls& ctl) {
        nav.poll(ctl,frame,m,selected);
        int n=int(m.nodes.size());
        if (actions::formatKey(KEY_V)) colors=!colors;
        if (actions::formatKey(KEY_M)) {measuring=!measuring; clear();}
        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) clear();
        if (actions::formatKey(KEY_C)) {
            plane.axis=plane.axis==2?-1:plane.axis+1;
            percent=50;
            plane.reverse=false;
            clear();
        }
        if (plane.axis>=0) {
            auto pressed=[](int k){return IsKeyPressed(k)||IsKeyPressedRepeat(k);};
            int step=int(pressed(KEY_RIGHT_BRACKET))-int(pressed(KEY_LEFT_BRACKET));
            if (step || IsKeyPressed(KEY_R)) clear();
            if (IsKeyPressed(KEY_R)) plane.reverse=!plane.reverse;
            percent=std::clamp(percent+step,0,100);
            int k=plane.axis;
            plane.value=m.low[k]+(m.high[k]-m.low[k])*(percent*.01);
        }
        if (IsKeyPressed(KEY_PAGE_DOWN) && offset+rows<n) offset+=rows;
        if (IsKeyPressed(KEY_PAGE_UP)) offset=std::max(0,offset-rows);
        if (actions::canvasClick()) {
            int x=GetMouseX(),y=GetMouseY();
            int id=offset+(y-46)/27;
            if (x>=696 && x<960 && y>=46 && y<46+27*rows && id<n) {
                if (x<732) {
                    m.show(id,!m.nodes[id].visible);
                    if (selected>=0 && !m.nodes[selected].visible) selected=-1;
                    solo=false;
                    clear();
                } else selected=selected==id?-1:id;
            } else if (x>=0 && x<696 && y>=92 && y<500) {
                auto h=click(nav.camera(ctl),x,y);
                if (measuring) {missed=h.id<0; ruler.add(h);}
                else {
                    selected=h.id;
                    if (selected>=0) offset=(selected/rows)*rows;
                }
            }
        }
        if (IsKeyPressed(KEY_S) && selected>=0) {
            for (auto& node:m.nodes) node.visible=false;
            m.show(selected,true);
            solo=true;
            clear();
        }
        if (actions::formatKey(KEY_A)) {
            for (auto& node:m.nodes) node.visible=true;
            solo=false;
            clear();
        }
    }
    void markers(Camera3D cam) const {
        if (!measuring || !ruler.count) return;
        Vector2 xy[2]{};
        for (int i=0;i<ruler.count;++i) {
            auto p=normalized(i?ruler.b.point:ruler.a.point);
            if (Vector3DotProduct(Vector3Subtract(p,cam.position),Vector3Subtract(cam.target,cam.position))<=0) return;
            xy[i]=GetWorldToScreen(p,cam);
            xy[i].x-=shift;
        }
        if (ruler.count==2) DrawLineEx(xy[0],xy[1],2,WHITE);
        for (int i=0;i<ruler.count;++i) {
            DrawCircleV(xy[i],5,BLACK);
            DrawCircleV(xy[i],3,i?SKYBLUE:YELLOW);
            ui::text(i?"B":"A",int(xy[i].x)+8,int(xy[i].y)-10,16,RAYWHITE);
        }
    }
    void draw(const Controls& ctl) const {
        BeginScissorMode(0,92,696,408);
        BeginMode3D(nav.camera(ctl));
        auto projection=rlGetMatrixProjection();
        if (nav.ortho) projection.m12=-2*shift/960.f;
        else projection.m8=2*shift/960.f;
        rlSetMatrixProjection(projection);
        rlDisableBackfaceCulling();
        int visible=0;
        const int mode=ctl.wire?RL_LINES:RL_TRIANGLES;
        std::array<Vector3,2048> edges;
        int used=0;
        auto emit=[](Vector3 q){rlVertex3f(q.x,q.y,q.z);};
        auto flush=[&](){
            if (!used) return;
            rlEnd();
            rlBegin(RL_LINES);
            rlColor4ub(70,255,238,255);
            for (int i=0;i<used;++i) emit(edges[i]);
            rlEnd();
            used=0;
            rlBegin(mode);
        };
        rlBegin(mode);
        section.begin(m,plane);
        Frustum frustum(nav.camera(ctl));
        auto eye=frustum.origin;
        for (int id=0;id<int(m.nodes.size());++id) {
            auto& n=m.nodes[id];
            if (n.part<0 || !n.visible || plane.removed(n) || frustum.outside(frame,n)) continue;
            auto& part=m.parts[n.part];
            bool hot=highlighted(id),shown=false;
            section.render(id,n,part,plane,[&](Vec q){return normalized(q);},[&](const Section::Face& poly){
                shown=true;
                auto p=poly.p;
                int rgb=poly.rgb;
                if (!colors || rgb<0) rgb=0x9fc5df;
                if (hot) rgb=0xffae34;
                float light=ctl.wire?1.f:poly.light;
                rlColor4ub(((rgb>>16)&255)*light,((rgb>>8)&255)*light,(rgb&255)*light,255);
                if (ctl.wire) {
                    for (int j=0;j<poly.count;++j) {emit(p[j]); emit(p[(j+1)%poly.count]);}
                } else {
                    for (int j=2;j<poly.count;++j) {emit(p[0]); emit(p[j-1]); emit(p[j]);}
                }
                if (poly.edge>=0) {
                    // Depth bias only the line overlay, never the sampled surface.
                    for (int j=0;j<2;++j)
                        edges[used++]=Vector3Lerp(p[(poly.edge+j)%poly.count],eye,.0001f);
                    if (used==int(edges.size())) flush();
                }
            });
            if (shown) ++visible;
        }
        flush();
        rlEnd();
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
        EndMode3D();
        markers(nav.camera(ctl));
        EndScissorMode();
        DrawRectangle(0,0,696,92,ui::panel);
        DrawRectangle(696,0,264,600,ui::panel);
        ui::text(TextFormat(title,m.format,visible,m.instances,int(m.parts.size()),m.solids,m.faces,m.triangles),14,9,17,ui::accent,670);
        auto a=m.low,b=m.high;
        ui::text(TextFormat(unit,m.sourceUnit.c_str(),b[0]-a[0],b[1]-a[1],b[2]-a[2]),14,39,16,RAYWHITE,670);
        ui::text(TextFormat(bounds,a[0],b[0],a[1],b[1],a[2],b[2]),14,65,15,LIGHTGRAY,670);
        if (m.roots!=m.transferred || m.degenerate || m.incomplete) ui::text(warning,14,100,16,ORANGE);
        ui::text(m.nodes.size()>size_t(m.instances)?tree:single,710,12,18,ui::accent);
        for (int j=0;j<rows && offset+j<int(m.nodes.size());++j) {
            int i=offset+j,y=46+j*27;
            auto& n=m.nodes[i];
            if (selected==i) DrawRectangle(697,y,263,26,{70,62,48,255});
            if (n.visible) DrawRectangle(708,y+6,13,13,n.part<0?ui::accent:LIGHTGRAY);
            else DrawRectangleLines(708,y+6,13,13,GRAY);
            int x=732+std::min(7,n.depth)*12;
            ui::text(n.label,x,y+3,16,highlighted(i)?ORANGE:n.visible?RAYWHITE:GRAY,950-x);
        }
        ui::text(TextFormat("%i / %i",offset/rows+1,(int(m.nodes.size())+rows-1)/rows),888,13,14,LIGHTGRAY);
        ui::text(solo?isolated:pages,710,487,15,solo?ORANGE:LIGHTGRAY);
        ui::text(meta,710,511,15,LIGHTGRAY);
        ui::text(focusHint,710,533,15,LIGHTGRAY);
        ui::text(TextFormat("%s  /  %s",axisNames[nav.axis],projectionNames[nav.ortho]),710,576,15,ui::accent);
        if (selected>=0) {
            auto& n=m.nodes[selected];
            a=n.low; b=n.high;
            if (!measuring) ui::text(TextFormat(sizeText,b[0]-a[0],b[1]-a[1],b[2]-a[2]),14,503,16,ORANGE);
            ui::text(TextFormat(partName,n.definition.empty()?"-":n.definition.c_str()),710,555,15,ORANGE,240);
        }
        if (measuring) {
            if (ruler.count==2) {
                auto v=ruler.delta();
                ui::text(TextFormat(reading,ruler.length(),v[0],v[1],v[2]),14,503,16,ORANGE,670);
            } else ui::text(ruler.count?second:first,14,503,16,ORANGE);
            double tolerance=0;
            for (int i=0;i<ruler.count;++i) {
                int id=i?ruler.b.id:ruler.a.id;
                tolerance=std::max(tolerance,m.parts[m.nodes[id].part].deflection);
            }
            if (missed) ui::text(miss,14,529,15,ORANGE);
            else if (ruler.count) ui::text(TextFormat(accuracy,tolerance),14,529,15,RAYWHITE);
            else ui::text(note,14,529,15,LIGHTGRAY);
        } else ui::text(selectHint,14,529,16,RAYWHITE);
        ui::text(cutHelp,14,554,15,LIGHTGRAY);
        if (plane.axis>=0)
            ui::text(TextFormat(cutStatus,"XYZ"[plane.axis],plane.reverse?">=":"<=",plane.value),14,577,14,ui::accent);
        else ui::text(note,14,577,14,LIGHTGRAY);
    }
};
}
