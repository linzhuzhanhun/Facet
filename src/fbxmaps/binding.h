#pragma once
#include "../scene.h"
#include "../../vendor/ufbx.h"
#include <map>
#include <array>
#include <stdexcept>
#include <string_view>
#include <cmath>

namespace fbxmaps {
enum Role {Material,Normal,AO,Roughness,Metal,Count};
struct Choice {const ufbx_texture* texture=nullptr;bool ambiguous=false;};
inline Choice choose(const ufbx_material& mat,Role role) {
    Choice c;
    auto add=[&](const ufbx_texture* t) {
        if(!t)return;
        if(c.texture && c.texture!=t)c.ambiguous=true;
        c.texture=t;
    };
    // Only direct properties. Neither AmbientColor nor Bump implies AO or a normal map.
    for(auto& link:mat.textures) {
        std::string_view name(link.material_prop.data,link.material_prop.length);
        if((role==Normal && (name=="NormalMap" || name=="normal")) ||
           (role==AO && (name=="AmbientOcclusion" || name=="AO" || name=="ao" || name=="ambient_occlusion")) ||
           (role==Roughness && (name=="Roughness" || name=="roughness")) ||
           (role==Metal && (name=="Metalness" || name=="Metallic" || name=="metallic")))
            add(link.texture);
    }
    const auto& p=mat.pbr;
    auto map=role==Normal?&p.normal_map:role==AO?&p.ambient_occlusion:
             role==Roughness?&p.roughness:&p.metalness;
    // Avoid derived roughness (e.g. shininess) and other converted properties.
    if(map->texture && map->texture_enabled && map->texture->type==UFBX_TEXTURE_FILE) {
        if(role==Normal && mat.fbx.normal_map.texture==map->texture)add(map->texture);

    }
    if(c.texture && (c.texture->type!=UFBX_TEXTURE_FILE || c.texture->has_uv_transform ||
       c.texture->wrap_u!=UFBX_WRAP_REPEAT || c.texture->wrap_v!=UFBX_WRAP_REPEAT ||
       (map->texture==c.texture && !map->texture_enabled)))c.ambiguous=true;
    return c;
}
using UV=std::array<float,2>;
struct Layer {
    std::vector<UV> uv;
    std::vector<int> slots;
    int unbound=0,unsupported=0;
    void resolve(const Scene& scene,Role role) {
        unsupported=unbound=0;
        auto f=static_cast<const ufbx_scene*>(scene.source.get());
        if(!f || scene.bindings.size()!=scene.corners.size() || scene.corners.size()>600000)
            throw std::length_error("FBX map limit");
        std::map<const ufbx_material*,Choice> materials;
        std::map<std::pair<uint32_t,uint32_t>,const ufbx_vertex_vec2*> layers;
        size_t work=0;
        uv.assign(scene.corners.size(),{});
        slots.assign(scene.surfaces.size(),-1);
        for(size_t i=0;i<slots.size();i++) {
            auto b=scene.bindings[i*3];
            auto node=f->nodes[b.node];
            auto mesh=node->mesh;
            auto face=ufbx_find_face_index(mesh,b.corner);
            if(face>=mesh->faces.count){++unsupported;continue;}
            auto slot=mesh->face_material.count?mesh->face_material[face]:0;
            if(slot>=node->materials.count){++unbound;continue;}
            auto mat=node->materials[slot];
            auto entry=materials.try_emplace(mat);
            if(entry.second)entry.first->second=choose(*mat,role);
            auto choice=entry.first->second;
            auto tex=choice.texture;
            if(!tex){++unbound;continue;}
            if(choice.ambiguous){++unsupported;continue;}
            auto layer=layers.try_emplace(std::make_pair(mesh->typed_id,tex->typed_id),nullptr);
            auto& set=layer.first->second;
            if(layer.second) {
                std::string_view name(tex->uv_set.data,tex->uv_set.length);
                if(!name.empty()) {
                    if((work+=mesh->uv_sets.count)>1000000)throw std::length_error("FBX UV limit");
                    unsigned matches=0;
                    for(auto& item:mesh->uv_sets)if(std::string_view(item.name.data,item.name.length)==name) {
                        set=&item.vertex_uv;++matches;
                    }
                    if(matches>1)set=nullptr;
                    if(!matches && name=="default")set=&mesh->vertex_uv;
                } else set=&mesh->vertex_uv;
            }
            if(!set || !set->exists){++unsupported;continue;}
            bool valid=true;
            for(size_t j=i*3;j<i*3+3;j++) {
                auto corner=scene.bindings[j].corner;
                if(corner>=set->indices.count || set->indices[corner]>=set->values.count){valid=false;break;}
                auto p=(*set)[corner];
                if(!(std::abs(p.x)<=1e6 && std::abs(p.y)<=1e6)){valid=false;break;}
                uv[j]={float(p.x),1-float(p.y)};
            }
            if(valid)slots[i]=int(tex->typed_id);
            else ++unsupported;
        }
    }
};
}
