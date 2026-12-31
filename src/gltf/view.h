#pragma once
#include "../reference.h"
#include "../dimensions.h"
#include "../commands.h"
#include "../normals/overlay.h"
#include "model.h"
#include "../motion/player.h"
#include "../motion/overlay.h"
#include "../ui.h"
#include "../view.h"
namespace gltf {
inline const char *guide=zh::add("左键选面   M 切换材质通道   U 绑定 UV   T 贴图   V 顶点色   N 面法线   B 双面"),
    *stats=zh::add("glTF 2.0    实例 %i    材质 %i    UV %i    +Y 向上"),
    *sourceStats=zh::add("源图元合计    顶点 %i    索引边 %i    三角面 %i"),
    *worldStats=zh::add("实例展开    顶点 %i    索引边 %i    三角面 %i    未焊接"),
    *bounds=zh::add("整体尺寸    %.5g × %.5g × %.5g %s"),
    *modes[]={zh::add("底色近似"),zh::add("法线 RGB"),zh::add("遮蔽 R"),zh::add("粗糙度 G"),zh::add("金属度 B")},
    *raw=zh::add("原图通道，未乘因子，灰色表示未绑定"),
    *plain=zh::add("基础色与简化光照，非完整 PBR"),
    *unsupported=zh::add("未应用"),
    *alpha=zh::add("透明按不透明显示"),*anim=zh::add("动画仅静态（插值、目标或时长不支持）"),*extra=zh::add("可选扩展"),*emission=zh::add("自发光"),
    *selected=zh::add("面 %i    节点与材质    %s"),
    *slot=zh::add("贴图 %i    TEXCOORD_%i"),*absent=zh::add("当前通道无贴图"),
    *errors[]={zh::add("glTF 数据、层级或索引无效"),zh::add("glTF 超出资源预算"),
        zh::add("外部资源缺失或路径不安全"),zh::add("不支持必需扩展、压缩或纹理变换"),
        zh::add("不支持此属性布局、稀疏数据或 UV 绑定"),zh::add("不支持此蒙皮朝向或变形目标"),
        zh::add("图像无效或超限，仅支持 PNG 与 JPEG"),zh::add("仅支持三角形列表"),zh::add("纹理寻址不支持")};
inline const char* message(const std::exception& e) {
    auto error=dynamic_cast<const Error*>(&e);
    return errors[error?int(error->reason):0];
}
struct Document {
    Model model;
    View view;
    cornerlines::Overlay lines;
    Bounds base=view.bounds;
    motion::Player player;
    Frame scratch;
    joints::Overlay bones;
    std::vector<Point> animatedNormals;
    maps::Bank bank;
    ui::Labels labels;
    Mode mode=Base;
    size_t face=0;
    int location;
    std::vector<int> rawSlots;
    std::string warning;
    explicit Document(const std::string& path):model(load(path)),view(model.scene),
        bank(model.scene,path.c_str()),labels(model.scene) {
        if(model.animation || model.alpha || model.extension || model.emissive) {
            warning=unsupported;
            for(auto item:{model.animation?anim:nullptr,model.alpha?alpha:nullptr,
                    model.extension?extra:nullptr,model.emissive?emission:nullptr})
                if(item) warning+="  "+std::string(item);
        }
        for(size_t i=0;i<bank.items.size();i++) {
            auto texture=bank.items[i].texture;
            if(!texture.id) throw Error(Issue::Image);
            auto sampler=model.samplers[i];
            if(sampler.external) bank.items[i].state="Local";
            rlTextureParameters(texture.id,RL_TEXTURE_WRAP_S,sampler.s);
            rlTextureParameters(texture.id,RL_TEXTURE_WRAP_T,sampler.t);
            if(sampler.nearest) SetTextureFilter(texture,TEXTURE_FILTER_POINT);
        }
        bank.coverage=LoadShaderFromMemory(nullptr,R"glsl(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
uniform int channelMode;
out vec4 finalColor;
void main(){
    vec3 pixel=texture(texture0,fragTexCoord).rgb;
    if(channelMode>=2) pixel=vec3(pixel[channelMode-2]);
    finalColor=vec4(pixel*fragColor.rgb,1.0);
}
)glsl");
        if(bank.coverage.id==rlGetShaderIdDefault()) bank.coverage={};
        if(!bank.coverage.id) throw Error(Issue::Image);
        location=GetShaderLocation(bank.coverage,"channelMode");
        bank.displayCoverage=true;
        rawSlots.resize(model.part.size());
        for(auto i:model.part) both.push_back(model.parts[i].both);
    }
    void change(Mode next) {
        mode=next;model.select(mode);
        for(size_t i=0;i<rawSlots.size();i++) rawSlots[i]=model.scene.surfaces[i].texture;
        int v=int(mode);
        SetShaderValue(bank.coverage,location,&v,SHADER_UNIFORM_INT);
    }
    void pick(Controls& c) {
        auto mouse=GetMousePosition();
        if(c.maps || !IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || mouse.y<110 ||
           mouse.y>464 || (c.uv && mouse.x>=654)) return;
        auto ray=GetScreenToWorldRay(mouse,c.camera());
        auto forward=-Vector3DotProduct(ray.direction,c.direction());
        double nearest=rlGetCullDistanceFar()/forward;
        face=0;
        for(size_t i=0;i<view.points.size();i+=3) {
            auto a=view.points[i],b=view.points[i+1],d=view.points[i+2];
            if(!c.both && !model.parts[model.part[i/3]].both && Vector3DotProduct(ray.direction,
                Vector3CrossProduct(Vector3Subtract(b,a),Vector3Subtract(d,a)))>=0) continue;
            auto hit=GetRayCollisionTriangle(ray,a,b,d);
            if(!hit.hit || hit.distance>=nearest || hit.distance*forward<rlGetCullDistanceNear()) continue;
            nearest=hit.distance;face=i/3+1;
        }
        auto& list=model.scene.uvFaces;
        auto it=std::lower_bound(list.begin(),list.end(),face);
        if(it!=list.end() && *it==face) c.face=int(it-list.begin());
        else if(face)c.uv=false;
    }
    void draw(Controls& c,bool measuring=false) {
        auto& s=model.scene;
        auto interval=[&](size_t i){return motion::Range{0,s.actions[i].seconds,30};};
        player.pollTimeline(s,interval,[&](size_t clip,double t) {
            try { model.sample(clip,t,scratch); }
            catch(const Error& e) {return e.reason==Issue::Animated?motion::Issue::Unsupported:motion::Issue::Invalid;}
            if(!player.publish(view,base,scratch.points))return motion::Issue::Invalid;
            player.origins.swap(scratch.origins);
            animatedNormals.swap(scratch.normals);
            return motion::Issue::None;
        },[&]{player.publish(view,base,s.corners);});
        if(actions::pressed(actions::material)) {
            change(Mode((int(mode)+1)%Count));c.white=c.vertex=c.maps=false;
        }
        if((c.white || c.vertex) && mode!=Base) change(Base);
        bones.poll(model.rig);
        if(!measuring&&!bones.only())pick(c);
        SurfacePreview preview{player.active?animatedNormals:model.normals,mode==Base?nullptr:&rawSlots,&both,true};
        BeginMode3D(c.camera());
        if(!bones.only()){
            view.draw(s,c,bank,false,&preview);
            lines.poll();lines.draw(view,preview.normals);
        }
        if(!bones.only() && face && !c.uv) {
            auto point=[&](int j){return Vector3Lerp(view.points[3*(face-1)+j],c.camera().position,.001f);};
            for(int j=0;j<3;j++) DrawLine3D(point(j),point((j+1)%3),ORANGE);
        }
        EndMode3D();
        if(!bones.only())dimensions::draw(s,view.bounds,base,c,true);
        if(!bones.only())humanref::draw(s,base,c);
        bones.draw(model.rig,player.active?&player.origins:nullptr,base,c,s.metersPerUnit);
        if(c.statistics)DrawRectangle(0,0,960,54,ui::panel);
        const auto& src=model.sourceCounts;
        if(c.statistics)ui::text(TextFormat(stats,int(s.instances),int(s.materials),int(s.uvSets)),16,5,16,ui::accent,398);
        if(c.statistics)ui::text(TextFormat(sourceStats,int(src.vertices),int(src.edges),int(src.triangles)),426,5,15,RAYWHITE,524);
        auto a=view.bounds.lo,b=view.bounds.hi;
        if(c.statistics)ui::text(TextFormat(bounds,(b.x-a.x)*c.units.scale(s.metersPerUnit),(b.y-a.y)*c.units.scale(s.metersPerUnit),(b.z-a.z)*c.units.scale(s.metersPerUnit),c.units.symbol()),16,29,15,LIGHTGRAY,398);
        if(c.statistics)ui::text(TextFormat(worldStats,int(s.vertices),int(s.edges),int(s.triangles)),426,29,15,LIGHTGRAY,524);
        if(c.uv) {
            ui::uvPanel(s,c);
            if(!s.uvFaces.empty()) face=s.uvFaces[c.face];
        }
        if(face && !bones.only()) {
            auto& part=model.parts[model.part[face-1]];
            ui::text(TextFormat(selected,int(face),part.name.c_str()),16,64,16,RAYWHITE,610);
            auto map=part.maps[mode];
            ui::text(map.slot<0?absent:TextFormat(slot,map.slot+1,map.uv),16,89,15,ui::accent);
            if(!c.maps && map.slot>=0)c.selected=map.slot;
        }
        if(!warning.empty()) ui::text(warning,16,118,15,ORANGE,630);
        if(!bones.only()&&!c.maps&&!c.uv)lines.note();
        if(c.maps) ui::textures(s,c,bank);
        else if(c.vertex) ui::channels(c,16,472);
        DrawRectangle(0,535,960,65,ui::panel);
        ui::text(modes[mode],16,542,17,ui::accent);
        ui::text(mode==Base?plain:raw,180,542,16,LIGHTGRAY);
        if(!player.active)ui::text(guide,16,571,16,RAYWHITE,730);
        player.drawTimeline(s,interval);
    }
    std::vector<unsigned char> both;
};
}
