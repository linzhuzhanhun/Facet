#pragma once
#include "cloud.h"
#include "../ruler/tool.h"
#include "../ui.h"
#include <rlgl.h>
#include <filesystem>
#include <fstream>

namespace static3d {
inline bool accepts(const std::string& ext) {
    return ext==".amf" || ext==".3mf" || ext==".stl" || ext==".ply" || ext==".off" || ext==".coff" || ext==".xyz" || ext==".xyzrgb" || ext==".pcd";
}
inline Data load(const std::string& path,const std::string& ext) {
    auto p=std::filesystem::u8path(path);
    if (!std::filesystem::is_regular_file(p)) throw Error(Problem::Data,0);
    if (std::filesystem::file_size(p)>128*1024*1024) throw Error(Problem::Limit,0);
    std::ifstream in(p,std::ios::binary);
    if (ext==".off" || ext==".coff") return off(in);
    if (ext==".amf") return amf(in);
    if (ext==".3mf") return threeMF(in);
    if (ext==".stl") return stl(in);
    if (ext==".ply") return ply(in);
    if (ext==".pcd") return pcd(in);
    return xyz(in,ext==".xyzrgb");
}
inline const char *errors[]={
    zh::add("数据缺失或坐标无效"),zh::add("计数、大小或复杂度超限"),
    zh::add("字段或列数不匹配"),zh::add("列布局不匹配，XYZ 彩色点请声明 X Y Z R G B"),
    zh::add("面自交、退化、非平面或点数超出 3 至 128"),
    zh::add("顶点索引越界或无效"),zh::add("颜色范围或类型不符"),zh::add("不支持此格式变体、扩展或外部引用"),zh::add("此版本未启用 3MF，需要 libzip 和 Expat"),zh::add("此版本未启用 AMF，需要 Expat"),zh::add("压缩 AMF 需要 libzip")
};
inline const char *errorAt=zh::add("读取失败    第 %i 行    %s"),
    *summary=zh::add("%s    顶点 %i    原始面 %i    三角面 %i"),
    *bounds=zh::add("原始坐标    X %.8g ~ %.8g    Y %.8g ~ %.8g    Z %.8g ~ %.8g"),
    *cloudHelp=zh::add("- / + 点大小 %i px    F 聚焦    V 切换顶点色    +Y 朝上    单位未知"),
    *help=zh::add("左键选三角面    F 聚焦    Z 线框    V 切换顶点色    +Y 朝上    单位未知"),
    *printHelp=zh::add("左键选面    F 聚焦    Z 线框    F7 人比    源 Z 朝上    仅几何，忽略附加属性"),
    *printBounds=zh::add("毫米坐标    X %.8g ~ %.8g    Y %.8g ~ %.8g    Z %.8g ~ %.8g"),
    *printSize=zh::add("尺寸 XYZ    %.7g × %.7g × %.7g 毫米"),
    *picked=zh::add("选中三角面 %i"),
    *sizeLabel=zh::add("尺寸 XYZ    %.7g × %.7g × %.7g    单位未知"),
    *attributes=zh::add("未解释 STL 属性字节"),
    *rgb=zh::add("顶点色 RGB"), *plain=zh::add("单色"), *failure=zh::add("静态几何读取失败");
inline std::string message(const Error& e) {
    return e.line?TextFormat(errorAt,e.line,errors[int(e.reason)]):errors[int(e.reason)];
}
inline bool isPrint(const Data& d){return std::string_view(d.format)=="3MF (mm)" || std::string_view(d.format)=="AMF (mm)";}
struct Frame {
    Vec center{};
    double span=0;
    bool printing;
    explicit Frame(const Data& d):printing(isPrint(d)){
        for(int i=0;i<3;++i){
            span=std::max(span,d.high[i]-d.low[i]);
            center[i]=d.low[i]+(d.high[i]-d.low[i])*.5;
        }
    }
    Vector3 operator()(const Vec& p)const{
        auto axis=[&](int i){return span?float((p[i]-center[i])/span):0.f;};
        return printing?Vector3{axis(0),axis(2),-axis(1)}:Vector3{axis(0),axis(1),axis(2)};
    }
};
inline void drawGeometry(const Data& d,const Controls& ctl,Cloud& cloud,int* selection=nullptr) {
    Frame world(d);
    bool colors=ctl.vertex && d.colored;
    if (d.triangles.empty()) {
        cloud.poll();
        cloud.draw(d,ctl,ui::background);
    } else {
        auto camera=ctl.camera();
        auto mouse=GetMousePosition();
        bool pick=selection && actions::canvasClick() && mouse.y>100 && mouse.y<535;
        Ray ray{};
        double nearest=0,forward=0;
        if(pick) {
            *selection=0;
            ray=GetScreenToWorldRay(mouse,camera);
            forward=-Vector3DotProduct(ray.direction,ctl.direction());
            nearest=rlGetCullDistanceFar()/forward;
        }
        BeginMode3D(camera);
        rlDrawRenderBatchActive();
        rlDisableBackfaceCulling();
        rlBegin(ctl.wire?RL_LINES:RL_TRIANGLES);
        int triangle=0;
        for (auto t:d.triangles) {
            ++triangle;
            Vector3 p[3];
            for (int i=0;i<3;++i) p[i]=world(d.vertices[t[i]].p);
            if(pick) {
                auto hit=GetRayCollisionTriangle(ray,p[0],p[1],p[2]);
                if(hit.hit && hit.distance<nearest && hit.distance*forward>=rlGetCullDistanceNear()) {
                    nearest=hit.distance;*selection=triangle;
                }
            }
            auto n=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(p[1],p[0]),Vector3Subtract(p[2],p[0])));
            float light=.35f+.65f*std::abs(Vector3DotProduct(n,{.36f,.8f,.46f}));
            auto emit=[&](int i){
                auto c=d.vertices[t[i]].color;
                if (colors) rlColor4ub(c[0],c[1],c[2],255);
                else rlColor4ub(160*light,203*light,222*light,255);
                rlVertex3f(p[i].x,p[i].y,p[i].z);
            };
            for (int i=0;i<3;++i) {
                emit(i);
                if (ctl.wire) emit((i+1)%3);
            }
        }
        rlEnd();
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
        if(selection && *selection>0 && size_t(*selection)<=d.triangles.size()) {
            auto t=d.triangles[*selection-1];
            auto p=[&](int i){return Vector3Lerp(world(d.vertices[t[i]].p),camera.position,.001f);};
            for(int i=0;i<3;i++)DrawLine3D(p(i),p((i+1)%3),ORANGE);
        }
        EndMode3D();
    }
}
inline void draw(const Data& d,Controls& ctl,Cloud& cloud,ruler::Tool* measure=nullptr) {
    drawGeometry(d,ctl,cloud,measure?nullptr:&ctl.face);
    if(measure){
        Frame world(d);
        measure->update(ctl,world.span,world.printing?"mm":ruler::unknown,world.printing,ctl.wire,
                        d.triangles.size(),[&](ruler::Hit& hit){
            for(auto t:d.triangles)hit.offer(world(d.vertices[t[0]].p),world(d.vertices[t[1]].p),
                                              world(d.vertices[t[2]].p),true);
        });
    }
    if(ctl.statistics||d.triangles.empty())ui::text(TextFormat(isPrint(d)?printSize:sizeLabel,d.high[0]-d.low[0],d.high[1]-d.low[1],d.high[2]-d.low[2]),16,76,16,LIGHTGRAY,640);
    if(!measure&&ctl.face)ui::text(TextFormat(picked,ctl.face),670,76,16,ORANGE);
    if(std::string_view(d.format)=="STL LE *")ui::text(attributes,16,105,16,ORANGE);
    bool colors=ctl.vertex && d.colored;
    if(ctl.statistics||d.triangles.empty()){
        DrawRectangle(0,0,960,70,ui::panel);
        if(d.triangles.empty())ui::text(TextFormat("%s    顶点 %i",d.format,int(d.vertices.size())),16,9,20,ui::accent);
        else ui::text(TextFormat(summary,d.format,int(d.vertices.size()),int(d.faces),int(d.triangles.size())),16,9,20,ui::accent);
        ui::text(colors?rgb:plain,800,10,18,RAYWHITE);
        ui::text(TextFormat(isPrint(d)?printBounds:bounds,d.low[0],d.high[0],d.low[1],d.high[1],d.low[2],d.high[2]),16,40,16,LIGHTGRAY);
    }
    ui::text(d.triangles.empty()?TextFormat(cloudHelp,cloud.pointSize()):isPrint(d)?printHelp:help,16,542,16,RAYWHITE);
    ui::text(zh::guide,16,569,16,LIGHTGRAY);
}
}
