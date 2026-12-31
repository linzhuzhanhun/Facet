#include "model.h"
#include "../thumbnail/budget.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string_view>
// Reject overflow and partially parsed numeric fields rather than accepting a
// truncated offset/index. The parser owns its allocations until it returns.
namespace {
thread_local bool badNumber=false;
template<class T> T numberField(const char* token) {
    T v{};
    auto end=token+std::strlen(token);
    auto parsed=std::from_chars(token,end,v);
    if(parsed.ptr!=end || parsed.ec!=std::errc{} || !std::isfinite(v) || v<0) {
        badNumber=true;
        return 0;
    }
    return v;
}
}
#define CGLTF_ATOI(s) numberField<int>(s)
#define CGLTF_ATOLL(s) numberField<unsigned>(s)
#define CGLTF_IMPLEMENTATION
#include "../../vendor/cgltf.h"
#include "resources.h"

namespace gltf {
namespace {
using A=cgltf_accessor;
using V=std::array<float,4>;
V value(A* a,size_t i) {
    V v{0,0,0,1};
    require(i<a->count && cgltf_accessor_read_float(a,i,v.data(),4));
    for(float x:v) require(std::isfinite(x) && std::abs(x)<=1e12);
    return v;
}
void checkType(A* a,cgltf_type type,bool normalized=false) {
    require(a && a->type==type && (a->component_type==cgltf_component_type_r_32f?!a->normalized:
        normalized && a->normalized && (a->component_type==cgltf_component_type_r_8u ||
        a->component_type==cgltf_component_type_r_16u)),Issue::Layout);
}
Point cross(Point a,Point b) {
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
Point combine(Point a,Point b,Point c,V v) {
    return {a.x*v[0]+b.x*v[1]+c.x*v[2],a.y*v[0]+b.y*v[1]+c.y*v[2],a.z*v[0]+b.z*v[1]+c.z*v[2]};
}
struct Transform {
    Point a,b,c,t,x,y,z;
    double det;
    explicit Transform(cgltf_node* node) {
        float w[16];
        cgltf_node_transform_world(node,w);
        init(w);
    }
    explicit Transform(const float* w){init(w);}
    void init(const float* w) {
        for(int i=0;i<16;i++) {auto f=w[i]; require(std::isfinite(f) && std::abs(f)<=1e12);}
        a={w[0],w[1],w[2]};b={w[4],w[5],w[6]};c={w[8],w[9],w[10]};t={w[12],w[13],w[14]};
        x=cross(b,c);y=cross(c,a);z=cross(a,b);
        det=x.x*a.x+x.y*a.y+x.z*a.z;
        require(std::isfinite(det) && det!=0,Issue::Layout);
    }
    Point point(V v) const {
        auto p=combine(a,b,c,v);
        return {p.x+t.x,p.y+t.y,p.z+t.z};
    }
    Point normal(V v) const {
        auto p=combine(x,y,z,v);
        auto length=std::copysign(std::hypot(p.x,p.y,p.z),det);
        require(length!=0 && std::isfinite(length));
        return {p.x/length,p.y/length,p.z/length};
    }
};
std::string label(const char* name) {
    if(!name) return "-";
    std::string result;
    for(;*name;name++) {
        require(result.size()<256,Issue::Limit);
        result+=*name;
    }
    return result;
}
#include "animation.h"
struct Builder {
    size_t totalJoints=0;
    Input& input;
    Model out;
    Scene& scene=out.scene;
    thumb::Budget budget;
    std::map<cgltf_texture*,int> slots;
    std::vector<bool> seen;
    std::map<const cgltf_primitive*,size_t> edgeCounts;
    explicit Builder(Input& in):input(in),seen(in.data->nodes_count){}
    int image(cgltf_texture* tex) {
        if(slots.count(tex)) return slots.at(tex);
        require(slots.size()<64,Issue::Limit);
        auto img=tex->image;
        require(img && !tex->has_basisu && !tex->has_webp,Issue::Extension);
        require(bool(img->uri)!=bool(img->buffer_view),Issue::Image);
        Bytes bytes;
        if(img->uri) bytes=input.uri(img->uri,true);
        else {
            auto v=img->buffer_view;
            require(!v->stride && img->mime_type && v->size<=budget.bytes,Issue::Image);
            auto ptr=(const unsigned char*)v->buffer->data+v->offset;
            bytes.assign(ptr,ptr+v->size);
        }
        require(bytes.size()>=18,Issue::Image);
        bool png=std::memcmp(bytes.data(),"\x89PNG\r\n\x1a\n",8)==0;
        require(png || (bytes[0]==255 && bytes[1]==216),Issue::Image);
        auto mime=png?"image/png":"image/jpeg";
        if(img->mime_type) require(Text(img->mime_type)==mime,Issue::Image);
        if(img->uri && Text(img->uri).substr(0,5)=="data:") require(Text(img->uri).substr(5,Text(mime).size())==mime,Issue::Image);
        require(budget.allow(bytes.data(),bytes.size(),png?".png":".jpg"),Issue::Image);
        auto sam=tex->sampler;
        Sampler sampler{sam?int(sam->wrap_s):10497,sam?int(sam->wrap_t):10497,sam && sam->mag_filter==cgltf_filter_type_nearest, img->uri && Text(img->uri).substr(0,5)!="data:"};
        for(int wrap:{sampler.s,sampler.t}) require(wrap==33071 || wrap==33648 || wrap==10497,Issue::Sampler);
        out.samplers.push_back(sampler);
        int id=int(slots.size());
        slots[tex]=id;
        out.images.push_back(std::move(bytes));
        TextureInfo t;
        t.path=img->uri && Text(img->uri).substr(0,5)!="data:"?img->uri:"image_"+std::to_string(id)+(png?".png":".jpg");
        t.bytes=out.images.back().data();t.size=out.images.back().size();t.embedded=true;
        scene.textures.push_back(std::move(t));
        return id;
    }
    void bind(Part& part,Mode mode,const cgltf_texture_view& v,const char* role) {
        if(!v.texture)return;
        require(!v.has_transform,Issue::Extension);
        require(v.texcoord>=0 && v.texcoord<part.sets,Issue::Layout);
        int id=image(v.texture);
        part.maps[mode]={id,v.texcoord};
        auto& item=scene.textures[id];
        std::string usage=std::string(role)+" UV"+std::to_string(v.texcoord);
        if(item.role.find(usage)==std::string::npos) {
            if(!item.role.empty()) item.role+="  ";
            item.role+=usage;
        }
        if(item.bindings.empty())item.bindings=part.name;
        else if(item.bindings!=part.name) item.bindings="Multiple";
    }
    void primitive(cgltf_primitive& p,const Transform& w,const std::string& node,const Palette& bones) {
        require(out.parts.size()<8192 && p.attributes_count<=16,Issue::Limit);
        require(!p.has_draco_mesh_compression,Issue::Extension);
        require(!p.targets_count,Issue::Animated);
        require(p.type==cgltf_primitive_type_triangles,Issue::Mode);
        Geometry geometry(p);
        auto position=geometry.position,normal=geometry.normal;
        A *color=nullptr,*uv[2]{};
        for(size_t i=0;i<p.attributes_count;i++) {
            auto& a=p.attributes[i];
            Text semantic=a.name;
            require(semantic=="JOINTS_0" || semantic=="WEIGHTS_0" || semantic=="POSITION" || semantic=="NORMAL" || semantic=="TANGENT" ||
                semantic=="TEXCOORD_0" || semantic=="TEXCOORD_1" || semantic=="COLOR_0",Issue::Layout);
            auto set=[&](A*& dest){require(!dest && a.data);dest=a.data;};
            switch(a.type) {
            case cgltf_attribute_type_position:case cgltf_attribute_type_weights:case cgltf_attribute_type_joints:break;
            case cgltf_attribute_type_normal:break;
            case cgltf_attribute_type_texcoord:
                require(a.index==0||a.index==1,Issue::Layout);set(uv[a.index]);break;
            case cgltf_attribute_type_color:require(a.index==0,Issue::Layout);set(color);break;
            case cgltf_attribute_type_tangent:break;
            default:require(false,Issue::Layout);
            }
        }
        checkType(position,cgltf_type_vec3);
        if(normal)checkType(normal,cgltf_type_vec3);
        for(auto a:uv) if(a)checkType(a,cgltf_type_vec2,true);
        if(color)checkType(color,color->type==cgltf_type_vec3?cgltf_type_vec3:cgltf_type_vec4,true);
        require(!uv[1] || uv[0],Issue::Layout);
        if(p.indices) require(!p.indices->normalized);
        size_t count=p.indices?p.indices->count:position->count;
        require(count && count%3==0);
        require(scene.corners.size()+count<=900000 && scene.vertices+position->count<=1500000,Issue::Limit);
        Part part;
        part.name=node+" | "+(p.material?label(p.material->name):"-");
        part.sets=uv[1]?2:uv[0]?1:0;
        if(auto m=p.material) {
            part.both=m->double_sided;
            out.alpha|=m->alpha_mode!=cgltf_alpha_mode_opaque;
            out.emissive|=m->emissive_texture.texture!=nullptr;
            auto& mr=m->pbr_metallic_roughness;
            if(m->has_pbr_metallic_roughness) {
                auto f=mr.base_color_factor;
                for(int k=0;k<4;k++) require(f[k]>=0 && f[k]<=1);
                part.factor={f[0],f[1],f[2],1};
                bind(part,Base,mr.base_color_texture,"Base");
                bind(part,Roughness,mr.metallic_roughness_texture,"Rough.G");
                bind(part,Metallic,mr.metallic_roughness_texture,"Metal.B");
            }
            bind(part,Normal,m->normal_texture,"Normal");
            bind(part,Occlusion,m->occlusion_texture,"AO.R");
        }
        scene.hierarchy.push_back(part.name);
        scene.vertices+=position->count;
        scene.uvSets=std::max(scene.uvSets,size_t(part.sets));
        if(color)scene.colorSets=1;
        // Keep split vertices and primitive boundaries. No position-based welding.
        auto cached=edgeCounts.try_emplace(&p,0);
        std::vector<std::pair<unsigned,unsigned>> edges;
        if(cached.second)edges.reserve(count);
        unsigned tri[3]{};

        for(size_t i=0;i<count;i++) {
            auto j=w.det<0 && i%3?i-i%3+(3-i%3):i;
            auto k=p.indices?cgltf_accessor_read_index(p.indices,j):j;
            require(k<position->count);
            if(cached.second){
                tri[i%3]=unsigned(k);
                if(i%3==2)for(unsigned a=0;a<3;a++){
                    unsigned b=(a+1)%3;
                    if(tri[a]!=tri[b])edges.push_back(std::minmax(tri[a],tri[b]));
                }
            }
            auto world=bones.empty()?w:geometry.skin(k,bones);
            require((world.det<0)==(w.det<0),Issue::Animated);
            scene.corners.push_back(world.point(value(position,k)));
            out.normals.push_back(normal?world.normal(value(normal,k)):Point{});
            std::array<float,4> st{};
            for(int l=0;l<part.sets;l++) {
                auto v=value(uv[l],k);st[l*2]=v[0];st[l*2+1]=v[1];
            }
            out.uv.push_back(st);
            Attribute a;
            if(color) {
                auto v=value(color,k);
                for(auto x:v) require(x>=0 && x<=1);
                a.color={v[0],v[1],v[2],v[3]};
            }
            scene.attributes.push_back(a);
            if(i%3==0) {
                Surface f;f.colors=color!=nullptr;f.faceId=++scene.faces;
                scene.surfaces.push_back(f);out.part.push_back(unsigned(out.parts.size()));
                if(part.sets) scene.uvFaces.push_back(f.faceId);
            }
        }
        if(cached.second){
            std::sort(edges.begin(),edges.end());
            cached.first->second=std::unique(edges.begin(),edges.end())-edges.begin();
            out.sourceCounts.vertices+=position->count;
            out.sourceCounts.edges+=cached.first->second;
            out.sourceCounts.triangles+=count/3;
        }
        scene.edges+=cached.first->second;
        out.parts.push_back(std::move(part));
    }
    void visit(cgltf_node* n) {
        auto index=n-input.data->nodes;
        require(!seen[index]);seen[index]=true;

        require(!n->has_mesh_gpu_instancing,Issue::Extension);
        require(!n->has_matrix || !(n->has_translation || n->has_rotation || n->has_scale));
        if(n->has_matrix)require(n->matrix[3]==0 && n->matrix[7]==0 && n->matrix[11]==0 && n->matrix[15]==1);
        if(n->has_rotation) {
            double norm=0;for(auto f:n->rotation)norm+=f*f;
            require(std::abs(norm-1)<1e-4);
        }
        if(auto mesh=n->mesh) {
            if(n->skin) {
                totalJoints+=n->skin->joints_count;
                require(totalJoints<=32768,Issue::Limit);
            }
            auto nodes=input.data->nodes;
            auto bones=palette(n,nodes,nodes);
            cgltf_node identity{};
            identity.rotation[3]=identity.scale[0]=identity.scale[1]=identity.scale[2]=1;
            Transform world(n->skin?&identity:n);
            ++scene.instances;
            auto id=std::to_string(index)+" "+label(n->name);
            for(size_t i=0;i<mesh->primitives_count;i++) {
                out.segments.push_back({size_t(index),i,world.det<0});
                primitive(mesh->primitives[i],world,id,bones);
            }
        }
        for(size_t i=0;i<n->children_count;i++) visit(n->children[i]);
    }
    Model run() {
        auto& d=*input.data;
        out.extension=d.extensions_used_count!=0;
        try {validateClips(d,scene);}
        catch(const Error& e) {
            if(e.reason!=Issue::Animated) throw;
            scene.actions.clear();scene.clips=0;out.animation=true;
        }
        auto sceneRoot=d.scene?d.scene:d.scenes_count?d.scenes:nullptr;
        require(sceneRoot);
        for(size_t i=0;i<sceneRoot->nodes_count;i++) visit(sceneRoot->nodes[i]);
        require(!scene.corners.empty());
        for(size_t i=0;i<seen.size();i++) if(seen[i] && d.nodes[i].mesh && d.nodes[i].skin) {
            auto skin=d.nodes[i].skin;
            for(size_t j=0;j<skin->joints_count;j++) {
                auto joint=skin->joints[j];
                size_t id=joint-d.nodes;
                require(seen[id]);
                if(out.rig.index.count(id))continue;
                float w[16];
                cgltf_node_transform_world(joint,w);
                out.rig.add(id,{w[12],w[13],w[14]},label(joint->name));
            }
        }
        out.rig.link([&](size_t& id){
            auto parent=d.nodes[id].parent;
            if(!parent)return false;
            id=parent-d.nodes;return true;
        });
        scene.bones=out.rig.list.size();
        for(auto& joint:out.rig.list)scene.hierarchy.push_back(joint.name);
        scene.up="+Y";scene.metersPerUnit=1;scene.materials=d.materials_count;
        scene.triangles=scene.faces;
        out.select(Base);
        return std::move(out);
    }
};
}
void Model::select(Mode mode) {
    for(size_t i=0;i<part.size();i++) {
        auto& f=scene.surfaces[i];
        auto& p=parts[part[i]];
        auto map=p.maps[mode];
        f.texture=map.slot;f.base=p.factor;
        f.uv=p.sets>0;
        int set=map.uv;
        for(size_t k=3*i;k<3*i+3;k++) {
            scene.attributes[k].u=uv[k][2*set];
            scene.attributes[k].v=uv[k][2*set+1];
        }
    }
}
Model load(const std::string& path) {
    auto input=std::make_shared<Input>(fs::u8path(path));
    auto model=Builder(*input).run();
    if(model.scene.clips)model.source=std::move(input);
    return model;
}
void Model::sample(size_t clip,double seconds,Frame& result) const {
    require(source && clip<scene.clips && std::isfinite(seconds) && seconds>=0 &&
        seconds<=scene.actions[clip].seconds);
    auto& d=*source->data;
    auto& animation=d.animations[clip];
    std::vector<cgltf_node> nodes(d.nodes,d.nodes+d.nodes_count);
    for(auto& node:nodes) if(node.parent)node.parent=&nodes[node.parent-d.nodes];
    for(size_t i=0;i<animation.channels_count;i++) {
        auto& ch=animation.channels[i];
        apply(ch,seconds,nodes[ch.target_node-d.nodes]);
    }
    result.origins.resize(rig.list.size());
    for(size_t i=0;i<rig.list.size();i++) {
        float w[16];
        cgltf_node_transform_world(&nodes[rig.list[i].node],w);
        result.origins[i]={w[12],w[13],w[14]};
        require(joints::Rig::finite(result.origins[i]));
    }
    result.points.resize(scene.corners.size());result.normals.resize(normals.size());
    size_t cursor=0;
    Palette bones;
    cgltf_node* previous=nullptr;
    for(auto seg:segments) {
        auto node=&nodes[seg.node];
        if(previous!=node) {
            bones=palette(node,d.nodes,nodes.data());
            previous=node;
        }
        auto& p=node->mesh->primitives[seg.primitive];
        Geometry geometry(p);
        auto count=p.indices?p.indices->count:geometry.position->count;
        std::optional<Transform> rigid;
        if(!node->skin)rigid.emplace(node);
        for(size_t i=0;i<count;i++) {
            auto j=seg.reflected && i%3?i-i%3+(3-i%3):i;
            auto k=p.indices?cgltf_accessor_read_index(p.indices,j):j;
            auto world=rigid?*rigid:geometry.skin(k,bones);
            require((world.det<0)==seg.reflected,Issue::Animated);
            result.points[cursor]=world.point(value(geometry.position,k));
            result.normals[cursor]=geometry.normal?world.normal(value(geometry.normal,k)):Point{};
            cursor++;
        }
    }
    require(cursor==scene.corners.size());
}
}
