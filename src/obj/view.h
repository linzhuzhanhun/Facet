#pragma once
#include "../reference.h"
#include "../dimensions.h"
#include "../normals/overlay.h"
#include "model.h"
#include "../dae/import.h"
#include "../three_ds/import.h"
#include "../ui.h"
#include "../view.h"

namespace obj {
inline const char *guide=zh::add("左键选面    U 原面 UV    T 贴图    K 法线贴图原色    V 顶点色    N 面法线    B 双面"),
    *dsGuide=zh::add("左键选面    U UV    T 漫反射贴图    N 面法线    B 双面    Z 线框"),
    *dsStats=zh::add("3DS    网格 %i    三角形 %i    材质 %i    尺寸 XYZ %.5g × %.5g × %.5g %s (假定 %s)"),
    *dsNote=zh::add("源 Z 朝上    静态漫反射和面法线    忽略平滑组、透明和复杂效果"),
    *dsErrors[]={zh::add("3DS 数据块、面或索引无效"),zh::add("3DS 超出资源预算"),
        zh::add("3DS 不支持此动画、局部变换或贴图设置"),zh::add("3DS 拒绝不安全贴图路径")},
    *daeGuide=zh::add("左键选面    U 原面 UV    T 漫反射贴图    N 面法线    B 双面    F7 人形"),
    *daeStats=zh::add("DAE 1.4    实例 %i    原面 %i    三角形 %i    尺寸 XYZ %.5g × %.5g × %.5g %s"),
    *daeNote=zh::add("静态漫反射预览    +Y 向上    忽略透明、灯光和扩展效果"),
    *daeErrors[]={zh::add("DAE 结构、几何或索引无效"),zh::add("不支持此 DAE 版本、动画、控制器或属性布局"),
        zh::add("DAE 超出资源预算"),zh::add("DAE 拒绝不安全引用"),zh::add("此版本未启用 DAE，需要 Expat")},
    *stats=zh::add("OBJ    顶点 %i    原始边 %i    原面 %i    三角形 %i    材质 %i"),
    *objSize=zh::add("尺寸 XYZ    %.7g × %.7g × %.7g %s (假定 %s)    源轴向未知"),
    *part=zh::add("面 %i    对象 %s    组 %s    材质 %s"),
    *warn=zh::add("材质库或材质缺失"),*missing=zh::add("贴图不可用 %i 张，按 T 检查"),
    *ignored=zh::add("已跳过不支持的贴图或选项，凹凸图未作法线图"),
    *absent=zh::add("部分贴图面缺 UV"),*opacity=zh::add("透明按面顺序近似"),
    *raw=zh::add("仅查看 norm 原色，灰色表示无有效绑定"),
    *fail=zh::add("OBJ 或 MTL 读取失败"),
    *reason[]={zh::add("数据或索引无效"),zh::add("面自交、非平面或退化"),
        zh::add("超过资源上限"),zh::add("拒绝不安全的外部路径"),zh::add("不支持此语法")},
    *where=zh::add("%s 第 %i 行    %s");
inline std::string message(const std::exception& e) {
    if(auto ds=dynamic_cast<const three_ds::Error*>(&e))return dsErrors[int(ds->reason)];
    if(auto e2=dynamic_cast<const dae::Failure*>(&e))return daeErrors[int(e2->reason)];
    auto p=dynamic_cast<const Failure*>(&e);
    return p?TextFormat(where,p->mtl?"MTL":"OBJ",p->line,reason[int(p->reason)]):fail;
}
struct Document {
    Model model;
    View view;
    cornerlines::Overlay lines;
    thumb::Budget budget;
    maps::Bank bank;
    ui::Labels labels;
    size_t selected=0;
    int unavailable=0;
    bool normal=false;
    enum Format {Obj,Dae,Studio} format;
    const char* keys()const{return format==Studio?dsGuide:format==Dae?daeGuide:guide;}
    explicit Document(const std::string& file,const std::string& ext):
        model(ext==".3ds"?three_ds::load(file):ext==".dae"?dae::load(file):load(file)),view(model.scene),
        bank(model.scene,file.c_str(),&budget),labels(model.scene),format(ext==".3ds"?Studio:ext==".dae"?Dae:Obj) {
        // map_Kd RGB only. Opacity is solely the MTL scalar, never inferred from an image.
        bank.coverage=LoadShaderFromMemory(nullptr,R"glsl(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
out vec4 finalColor;
void main(){
    if(fragColor.a==0.0) discard;
    finalColor=vec4(texture(texture0,fragTexCoord).rgb*fragColor.rgb,fragColor.a);
}
)glsl");
        if(bank.coverage.id==rlGetShaderIdDefault()) bank.coverage={};
        if(!bank.coverage.id) throw std::runtime_error("shader");
        bank.displayCoverage=true;
        for(auto& item:bank.items) if(!item.texture.id) ++unavailable;
    }
    void pick(Controls& c) {
        auto mouse=GetMousePosition();
        if(c.maps || !IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || mouse.y<110 ||
           mouse.y>464 || (c.uv && mouse.x>=660)) return;
        auto ray=GetScreenToWorldRay(mouse,c.camera());
        auto forward=-Vector3DotProduct(ray.direction,c.direction());
        double nearest=rlGetCullDistanceFar()/forward;
        selected=0;
        const auto& s=model.scene;
        for(size_t i=0;i<view.points.size();i+=3) {
            auto& face=s.surfaces[i/3];
            if(!normal && !c.white && !c.vertex && !face.base.a) continue;
            auto a=view.points[i],b=view.points[i+1],d=view.points[i+2];
            if(!c.both && Vector3DotProduct(ray.direction,Vector3CrossProduct(
                Vector3Subtract(b,a),Vector3Subtract(d,a)))>=0) continue;
            auto hit=GetRayCollisionTriangle(ray,a,b,d);
            if(!hit.hit || hit.distance>=nearest || hit.distance*forward<rlGetCullDistanceNear()) continue;
            nearest=hit.distance;
            selected=face.faceId;
            int slot=normal?model.normalMap[i/3]:face.texture;
            if(slot>=0) c.selected=slot;
        }
        auto it=std::lower_bound(s.uvFaces.begin(),s.uvFaces.end(),selected);
        if(it!=s.uvFaces.end() && *it==selected) c.face=int(it-s.uvFaces.begin());
        else if(selected) c.uv=false;
    }
    void draw(Controls& c,bool measuring=false) {
        auto& s=model.scene;
        if(format==Obj && IsKeyPressed(KEY_K)) {normal=!normal;c.white=c.vertex=c.maps=c.uv=false;}
        if(c.white || c.vertex) normal=false;
        if(!measuring)pick(c);
        SurfacePreview preview{model.normals,normal?&model.normalMap:nullptr};
        BeginMode3D(c.camera());
        view.draw(s,c,bank,false,&preview);
        if(format==Obj){lines.poll();lines.draw(view,model.normals);}
        if(selected && !c.uv) for(size_t i=0;i<s.surfaces.size();i++) {
            if(s.surfaces[i].faceId!=selected) continue;
            auto point=[&](int j){return Vector3Lerp(view.points[3*i+j],c.camera().position,.001f);};
            for(int j=0;j<3;j++) DrawLine3D(point(j),point((j+1)%3),ORANGE);
        }
        EndMode3D();
        dimensions::draw(s,view.bounds,view.bounds,c,true);
        humanref::draw(s,view.bounds,c);
        if(c.statistics)DrawRectangle(0,0,960,54,ui::panel);
        double units=c.units.scale(s.metersPerUnit);
        if(format==Studio) {
            auto a=view.bounds.lo,b=view.bounds.hi;
            if(c.statistics)ui::text(TextFormat(dsStats,int(s.instances),int(s.faces),int(s.materials),(b.x-a.x)*units,(b.y-a.y)*units,(b.z-a.z)*units,c.units.symbol(),lengths::symbols[c.units.assumed]),16,15,17,ui::accent,926);
            if(!c.maps&&!c.vertex)ui::text(dsNote,16,476,15,LIGHTGRAY);
        } else if(format==Dae) {
            auto a=view.bounds.lo,b=view.bounds.hi;
            if(c.statistics)ui::text(TextFormat(daeStats,int(s.instances),int(s.faces),int(s.triangles),(b.x-a.x)*units,(b.y-a.y)*units,(b.z-a.z)*units,c.units.symbol()),16,15,17,ui::accent,926);
            if(!c.maps&&!c.vertex)ui::text(daeNote,16,476,15,LIGHTGRAY);
        } else {
            auto a=view.bounds.lo,b=view.bounds.hi;
            if(c.statistics)ui::text(TextFormat(stats,int(s.vertices),int(s.edges),int(s.faces),int(s.triangles),int(s.materials)),16,5,17,ui::accent,926);
            if(c.statistics)ui::text(TextFormat(objSize,(b.x-a.x)*units,(b.y-a.y)*units,(b.z-a.z)*units,c.units.symbol(),lengths::symbols[c.units.assumed]),16,29,16,LIGHTGRAY,926);
        }
        if(c.uv) {
            ui::uvPanel(s,c);
            if(!s.uvFaces.empty()) selected=s.uvFaces[c.face];
        }
        if(selected) {
            auto& info=model.parts[model.part[selected-1]];
            ui::text(TextFormat(part,int(selected),info.object.c_str(),info.group.c_str(),info.material.c_str()),16,62,16,RAYWHITE,630);
        }
        int y=90;
        auto note=[&](const char* t){ui::text(t,16,y,15,ORANGE,630);y+=23;};
        if(model.missing) note(warn);
        if(unavailable) note(TextFormat(missing,unavailable));
        if(model.noUV) note(absent);
        if(model.ignored) note(ignored);
        if(model.opacity) note(opacity);
        if(normal) note(raw);
        if(!c.maps&&!c.uv)lines.note();
        if(c.maps) ui::textures(s,c,bank);
        else if(c.vertex) ui::channels(c,16,472);
        DrawRectangle(0,534,960,66,ui::panel);
        ui::text(keys(),16,541,16,RAYWHITE);
        ui::text(zh::guide,16,570,16,LIGHTGRAY);
    }
};
}
