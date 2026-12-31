#pragma once
#include "../new_file.h"
#include "../transform/project.h"
#include "../../vendor/ufbx.h"
#include <string_view>
#include <cstring>
#include <limits>

namespace placement::fbxsave {
namespace fs=std::filesystem;
enum class Issue { Unsupported, Source, Verify, Exists, Write, Shear };
inline void require(bool ok,Issue error=Issue::Unsupported) {if(!ok) throw error;}
inline std::string_view str(ufbx_string s){return {s.data,s.length};}
inline auto parseScene(const std::string& text) {
    ufbx_load_opts o{};
    o.file_format=UFBX_FILE_FORMAT_FBX;
    o.strict=true;o.retain_dom=true;o.node_depth_limit=32;
    o.temp_allocator.memory_limit=o.result_allocator.memory_limit=64u<<20;
    std::unique_ptr<ufbx_scene,decltype(&ufbx_free_scene)> s(
        ufbx_load_memory(text.data(),text.size(),&o,nullptr),ufbx_free_scene);
    require(s && (s->metadata.version==7400 || (!s->metadata.ascii && s->metadata.version==7500)) && !s->metadata.warnings.count);
    auto a=s->settings.axes,b=ufbx_axes_right_handed_y_up;
    require(a.up==b.up && a.front==b.front && a.right==b.right &&
        ufbx_find_prop(&s->settings.props,"UnitScaleFactor") &&
        std::isfinite(s->settings.unit_meters) && s->settings.unit_meters>0);
    require(s->nodes.count==2 && s->meshes.count==1 && s->meshes[0]->instances.count==1 &&
        s->nodes[1]->mesh==s->meshes[0] && s->nodes[1]->parent==s->root_node);
    return s;
}
inline void subset(const ufbx_scene& s) {
    bool binary=!s.metadata.ascii;
    int objects=0,models=0,meshes=0;
    for(auto section:s.dom_root->children) {
        auto name=str(section->name);
        if(name=="Objects") {
            ++objects;
            for(auto obj:section->children) {
                auto kind=str(obj->name);
                if(kind=="Model") {
                    ++models;
                    for(auto p:obj->children) {
                        auto k=str(p->name);
                        require(k=="Version" || (binary && (k=="Properties70" || k=="MultiLayer" ||
                            k=="MultiTake" || k=="Shading" || k=="Culling")));
                    }
                } else if(kind=="Geometry") {
                    ++meshes;
                    for(auto p:obj->children) {
                        auto k=str(p->name);
                        require(k=="Vertices" || k=="PolygonVertexIndex" || k=="Layer" ||
                            k=="LayerElementUV" || k=="LayerElementColor" || k=="LayerElementNormal" ||
                            k=="LayerElementMaterial" || k=="LayerElementSmoothing" || k=="Edges" ||
                            k=="GeometryVersion" || (binary && k=="Properties70" && !p->children.count));
                    }
                } else require(kind=="Material" || kind=="Texture" || kind=="Video");
            }
        } else require(name=="GlobalSettings" || name=="FBXHeaderExtension" || name=="Connections" ||
            (binary && (name=="FileId" || name=="Creator" || name=="CreationTime" ||
             name=="Definitions" || name=="Documents" || (name=="References" && !section->children.count) || (name=="Takes" && section->children.count==1 && ufbx_dom_find(section,"Current")))));
    }
    require(objects==1 && models==1 && meshes==1);
    if(binary) {
        auto scale=s.nodes[1]->local_transform.scale;
        require(scale.x>0 && scale.y>0 && scale.z>0);
        require(s.nodes[1]->rotation_order==UFBX_ROTATION_ORDER_XYZ && !s.anim_stacks.count &&
                !s.skin_deformers.count && !s.blend_deformers.count);
        return;
    }
    auto& m=s.nodes[1]->geometry_to_world;
    for(int i=0;i<12;i++) require(m.v[i]==ufbx_identity_matrix.v[i]);
}
inline bool closeEnough(double a,double b) {
    return std::isfinite(a) && std::isfinite(b) && std::abs(a-b)<=1e-9*std::max(1.,std::abs(b));
}
#include "binary.h"
inline ufbx_matrix deltaMatrix(const Map& map,Vec offset) {
    ufbx_matrix delta{};
    for(int i=0;i<3;i++) {
        for(int j=0;j<3;j++) delta.v[3*j+i]=map.m[i][j];
        delta.v[9+i]=offset[i];
    }
    return delta;
}
inline void verify(const ufbx_scene& a,const ufbx_scene& b,const Map& map,Vec offset,double span) {
    auto check=[](bool v){require(v,Issue::Verify);};
    auto x=a.nodes[1],y=b.nodes[1];
    check(str(x->name)==str(y->name) && a.settings.unit_meters==b.settings.unit_meters &&
          x->materials.count==y->materials.count && a.textures.count==b.textures.count);
    for(size_t i=0;i<x->materials.count;i++)
        check(str(x->materials[i]->name)==str(y->materials[i]->name));
    auto& m=y->geometry_to_world;
    auto delta=deltaMatrix(map,offset);
    auto expected=ufbx_matrix_mul(&delta,&x->geometry_to_world);
    for(int i=0;i<3;i++) {
        for(int j=0;j<3;j++) check(closeEnough(m.v[3*j+i],expected.v[3*j+i]));
        check(closeEnough(m.v[9+i],expected.v[9+i]));
    }
    auto u=x->mesh,v=y->mesh;
    check(u->num_vertices==v->num_vertices && u->num_indices==v->num_indices &&
        u->num_faces==v->num_faces && u->uv_sets.count==v->uv_sets.count &&
        u->face_material.count==v->face_material.count);
    for(size_t i=0;i<u->face_material.count;i++) check(u->face_material[i]==v->face_material[i]);
    for(size_t i=0;i<u->num_faces;i++) check(u->faces[i].num_indices==v->faces[i].num_indices);
    check(u->uv_sets.count<=8 && u->vertex_indices.count==u->num_indices &&
          v->vertex_indices.count==v->num_indices);
    for(size_t i=0;i<u->num_indices;i++) {
        check(u->vertex_indices[i]==v->vertex_indices[i]);
        for(size_t j=0;j<u->uv_sets.count;j++) {
            auto& left=u->uv_sets[j].vertex_uv;
            auto& right=v->uv_sets[j].vertex_uv;
            check(i<left.indices.count && i<right.indices.count &&
                  left.indices[i]<left.values.count && right.indices[i]<right.values.count);
            auto p=left[i],q=right[i];
            check(p.x==q.x && p.y==q.y);
        }
    }
    if(!a.metadata.ascii) {
        auto& left=u->vertex_normal;
        auto& right=v->vertex_normal;
        check(left.exists==right.exists);
        if(left.exists) {
            check(left.indices.count==u->num_indices && right.indices.count==u->num_indices);
            auto before=ufbx_matrix_for_normals(&expected);
            auto after=ufbx_matrix_for_normals(&m);
            for(size_t i=0;i<u->num_indices;i++) {
                check(left.indices[i]<left.values.count && right.indices[i]<right.values.count);
                auto p=ufbx_vec3_normalize(ufbx_transform_direction(&before,left[i]));
                auto q=ufbx_vec3_normalize(ufbx_transform_direction(&after,right[i]));
                for(int j=0;j<3;j++) check(closeEnough(p.v[j],q.v[j]));
            }
        }
    }
    auto c=map.pivot;
    for(size_t i=0;i<u->num_vertices;i++) {
        auto p=ufbx_transform_position(&x->geometry_to_world,u->vertices[i]),q=ufbx_transform_position(&m,v->vertices[i]);
        auto r=map.relative({p.x,p.y,p.z});
        check(std::abs((q.x-c.x)-r[0])<=span*1e-8 && std::abs((q.y-c.y)-r[1])<=span*1e-8 &&
              std::abs((q.z-c.z)-r[2])<=span*1e-8);
    }
}
inline std::string transform(std::string text,const Bounds& box,const Pose& pose) {
    require(text.size()<=(16u<<20) && valid(pose,box.span) && !(pose==Pose{}));
    auto center=box.center();
    require(std::isfinite(center.x) && std::isfinite(center.y) && std::isfinite(center.z));
    Map map(pose,center);
    auto offset=map.relative({0,0,0});
    offset[0]+=center.x;offset[1]+=center.y;offset[2]+=center.z;
    for(double t:offset) require(std::isfinite(t));
    if(text.compare(0,20,"Kaydara FBX Binary  ")==0) {
        BinarySlots slots{text};
        slots.validate();
        auto original=parseScene(text);
        require(!original->metadata.ascii && original->metadata.version==slots.version);
        subset(*original);
        auto delta=deltaMatrix(map,offset);
        auto desired=ufbx_matrix_mul(&delta,&original->nodes[1]->geometry_to_world);
        slots.apply(desired);
        auto result=parseScene(text);
        verify(*original,*result,map,offset,box.span);
        return text;
    }
    for(unsigned char c:text) require(c>=32 || c==9 || c==10 || c==13);
    auto original=parseScene(text);
    subset(*original);
    // Only insert into a unique, single-line Model opener. No reserialization of asset data.
    size_t found=text.npos;
    for(size_t line=0;line<text.size();) {
        auto eol=text.find('\n',line);
        auto pos=line;
        while(pos<text.size() && (text[pos]==' ' || text[pos]=='\t')) ++pos;
        if(text.compare(pos,6,"Model:")==0) {
            require(found==text.npos);
            found=pos;
        }
        if(eol==text.npos) break;
        line=eol+1;
    }
    require(found!=text.npos);
    auto end=text.find('\n',found);
    require(end!=text.npos && end-found<2048);
    auto header=text.substr(found,end-found);
    require(header.find_first_of(";{}")==header.find_last_not_of(" \t\r") &&
        header.find('{')!=header.npos && header.find("\"Mesh\"")!=header.npos);
    std::ostringstream out;out.imbue(std::locale::classic());out<<std::setprecision(17);
    out<<"  Properties70: {\n";
    auto property=[&](const char* key,Vec v) {
        out<<"   P: \"Lcl "<<key<<"\", \"Lcl "<<key<<"\", \"\", \"A\","<<v[0]<<','<<v[1]<<','<<v[2]<<'\n';
    };
    property("Translation",offset);property("Rotation",pose.degrees);property("Scaling",pose.scale);
    out<<"  }\n";
    text.insert(end+1,out.str());
    auto result=parseScene(text);
    auto model=result->nodes[1]->element.dom_node;
    require(model && ufbx_dom_find(model,"Properties70"),Issue::Verify);
    verify(*original,*result,map,offset,box.span);
    return text;
}
inline fs::path save(fs::path src,project::Identity id,const Bounds& box,const Pose& pose) {
    require(id.bytes && id.bytes<=(16u<<20) && fs::is_regular_file(fs::symlink_status(src)),Issue::Source);
    std::ifstream in(src,std::ios::binary);
    std::string text(id.bytes,'\0');
    require(in.read(text.data(),text.size()) && in.peek()==EOF && !in.bad() &&
            project::digest(text.data(),text.size())==id.hash,Issue::Source);
    auto data=transform(std::move(text),box,pose);
    auto dst=src;dst.replace_extension(".transformed.fbx");
    FILE* f=output::createNew(dst);
    if(!f) throw errno==EEXIST?Issue::Exists:Issue::Write;
    bool ok=std::fwrite(data.data(),1,data.size(),f)==data.size();
    require(std::fclose(f)==0 && ok,Issue::Write);
    auto actual=project::identify(dst);
    require(actual.bytes==data.size() && actual.hash==project::digest(data.data(),data.size()),Issue::Write);
    return dst;
}
}
