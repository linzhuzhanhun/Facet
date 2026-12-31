#include <cstdio>
#include <cctype>
#include "scene.h"
#include "ufbx.h"
#include <algorithm>
#include <cmath>
#include <utility>
#include <map>
#include <string_view>
#include <stdexcept>
// Blender binary FBX exports separate texture objects for base and alpha.
static ImageAlpha blenderAlpha(const ufbx_material& m,const ufbx_texture& base,Scene& scene) {
    auto alpha=m.fbx.transparency_factor.texture;
    // Independent Color and Alpha sockets can serialize to the same FBX
    // connection. Never substitute the diffuse image's alpha for that mask.
    if (alpha && alpha->has_file && base.has_file && alpha->file_index!=base.file_index) {
        scene.textures.at(alpha->typed_id).unresolvedOpacity=true;
        return ImageAlpha::Opaque;
    }
    if (ufbx_find_real(&m.props,"Opacity",-1)!=1 ||
        ufbx_find_real(&m.props,"TransparencyFactor",-1)!=0 ||
        m.fbx.transparency_color.texture || m.pbr.opacity.texture) return ImageAlpha::Legacy;
    if (!alpha) return ImageAlpha::Opaque;
    auto name=[](ufbx_string s){return std::string_view(s.data,s.length);};
    if (!base.has_file || !alpha->has_file || alpha->file_index!=base.file_index ||
        name(alpha->uv_set)!=name(base.uv_set) || alpha->wrap_u!=base.wrap_u || alpha->wrap_v!=base.wrap_v)
        return ImageAlpha::Legacy;
    for (int i=0;i<12;i++) if (alpha->uv_to_texture.v[i]!=base.uv_to_texture.v[i])
        return ImageAlpha::Legacy;
    return ImageAlpha::Connected;
}
static Scene parseFbx(const char* path,bool batch,const void* memory,size_t bytes) {
    ufbx_load_opts opts{};
    opts.file_format = UFBX_FILE_FORMAT_FBX;
    opts.target_axes = ufbx_axes_right_handed_y_up;
    opts.load_external_files = false;
    if(batch) {
        opts.temp_allocator.memory_limit=128u<<20;
        opts.result_allocator.memory_limit=192u<<20;
        opts.node_depth_limit=128;
    }
    ufbx_error error{};
    std::shared_ptr<ufbx_scene> file(memory?ufbx_load_memory(memory,bytes,&opts,&error):
                                     ufbx_load_file(path,&opts,&error),ufbx_free_scene);
    if (!file) {
        char msg[512]{};
        ufbx_format_error(msg,sizeof msg,&error);
        throw std::runtime_error(msg);
    }
    if(batch) {
        auto limit=[](){throw std::length_error("FBX batch limit");};
        if(file->textures.count+file->videos.count>128 || file->nodes.count>20000 ||
           file->materials.count>2048 || file->connections_src.count>100000) limit();
        size_t remaining=500000;
        for(auto mesh:file->meshes) {
            size_t count=mesh->instances.count;
            if(!count) continue;
            if(mesh->num_triangles>remaining/count || mesh->num_indices>2000000 ||
               mesh->max_face_triangles>4096) limit();
            remaining-=mesh->num_triangles*count;
        }
    }
    Scene s;
    s.source = file;
    // Reserve the expanded triangle stream, not the unique mesh count.
    // Never let an oversized instance expansion force a speculative allocation.
    constexpr size_t reserveLimit=1000000;
    size_t expanded=0;
    for(auto mesh:file->meshes){
        size_t n=mesh->instances.count;
        if(n && mesh->num_triangles>(reserveLimit-expanded)/n){expanded=0;break;}
        expanded+=mesh->num_triangles*n;
    }
    s.surfaces.reserve(expanded);
    s.corners.reserve(3*expanded);
    s.attributes.reserve(3*expanded);
    if(!batch)s.bindings.reserve(std::min<size_t>(3*expanded,600000));
    auto& settings = file->settings;
    const char* axes[] = {"+X","-X","+Y","-Y","+Z","-Z","?"};
    s.up = ufbx_find_prop(&settings.props,"UpAxis") ? axes[settings.axes.up] : "?";
    auto unit = ufbx_find_prop(&settings.props,"UnitScaleFactor");
    if (unit && std::isfinite(unit->value_real) && unit->value_real > 0)
        s.metersPerUnit = unit->value_real * 0.01;
    s.materials = file->materials.count;
    s.bones = file->bones.count;
    s.skins = file->skin_deformers.count;
    s.clips = file->anim_stacks.count;
    for (auto bone:file->bones) for (auto node:bone->instances) {
        std::string parent=node->parent && node->parent->bone?node->parent->name.data:"";
        s.hierarchy.push_back((parent.empty()?"":parent+" > ")+node->name.data);
    }
    for (auto skin:file->skin_deformers) {
        s.clusters+=skin->clusters.count;
        s.weights+=skin->weights.count;
    }
    for (auto stack:file->anim_stacks) {
        s.actions.push_back({stack->name.data,stack->time_end-stack->time_begin});
    }
    for (auto curve:file->anim_curves) s.keys+=curve->keyframes.count;
    for (auto t : file->textures) {
        auto name = t->relative_filename.length ? t->relative_filename :
                    t->absolute_filename.length ? t->absolute_filename : t->filename;
        auto blob=t->content;
        if (!blob.size && t->has_file) blob=file->texture_files[t->file_index].content;
        s.textures.push_back({std::string(name.data,name.length),blob.size!=0,"",
                              static_cast<const unsigned char*>(blob.data),blob.size});
    }
    auto mark=[&](ufbx_texture* t,const std::string& role) {
        if (!t) return;
        auto add=[&](ufbx_texture* tex) {
            auto& r=s.textures.at(tex->typed_id).role;
            if (r.find(role)==std::string::npos) r+=(r.empty()?"":" / ")+role;
        };
        add(t);
        for (auto child:t->file_textures) add(child);
    };
    for (auto mat:file->materials) {
        mark(mat->pbr.base_color.texture,"Base");
        mark(mat->fbx.diffuse_color.texture,"Base");
        mark(mat->pbr.normal_map.texture,"Normal");
        mark(mat->fbx.normal_map.texture,"Normal");
        mark(mat->pbr.roughness.texture,"Roughness");
        mark(mat->pbr.metalness.texture,"Metal");
        mark(mat->pbr.ambient_occlusion.texture,"AO");
        for (auto& link:mat->textures) {
            std::string prop(link.material_prop.data,link.material_prop.length);
            auto pos=prop.find_last_of("|.:");
            auto key=prop.substr(pos==std::string::npos?0:pos+1);
            key.erase(std::remove_if(key.begin(),key.end(),[](char c){return c=='_'||c==' ';}),key.end());
            for (auto& ch:key) ch=char(std::tolower((unsigned char)ch));
            std::string role;
            if (key=="basecolor" || key=="diffusecolor" || key=="albedo") role="Base";
            else if (key=="normalmap" || key=="normal") role="Normal";
            else if (key=="roughness" || key=="roughnessmap") role="Roughness";
            else if (key=="metalness" || key=="metallic") role="Metal";
            else if (key=="ambientocclusion" || key=="ao" || key=="occlusion") role="AO";
            else if (key=="emissivecolor" || key=="emission") role="Emission";
            else if (key=="specularcolor") role="Specular";
            else if (key=="transparencyfactor") role="TransparencyFactor";
            else if (key=="opacity") role="Opacity";
            else if (key=="transparentcolor") role="TransparentColor";
            else if (key=="ambientcolor") role="AmbientColor";
            else if (key=="reflectioncolor") role="ReflectionColor";
            if (!role.empty()) mark(link.texture,role);
            auto describe=[&](ufbx_texture* t) {
                auto& tex=s.textures.at(t->typed_id);
                if (!tex.bindings.empty()) tex.bindings+=" | ";
                tex.bindings+=std::string(mat->name.data,mat->name.length)+"."+prop;
            };
            describe(link.texture);
            for (auto child:link.texture->file_textures)
                if (child!=link.texture) describe(child);
        }
    }
    for (auto v:file->videos) {
        if (std::any_of(file->textures.begin(),file->textures.end(),
                        [&](auto t){return t->video==v;})) continue;
        auto path=v->relative_filename.length?v->relative_filename:v->filename;
        if (!path.length && !v->content.size) continue;
        s.textures.push_back({std::string(path.data,path.length),v->content.size!=0,"Unknown",
                              static_cast<const unsigned char*>(v->content.data),v->content.size,"Loose video"});
    }
    for (auto& tex:s.textures) {
        if (tex.role.empty() && !tex.bindings.empty()) tex.role="Other";
        if (tex.role.empty()) tex.role="Unknown";
    }
    std::vector<ImageAlpha> alphaModes(file->materials.count,ImageAlpha::Legacy);
    if (file->metadata.exporter==UFBX_EXPORTER_BLENDER_BINARY) {
        for (auto mat:file->materials) {
            auto tex=mat->fbx.diffuse_color.texture;
            if (tex && (!mat->pbr.base_color.texture || mat->pbr.base_color.texture==tex))
                alphaModes[mat->typed_id]=blenderAlpha(*mat,*tex,s);
        }
    }
    for (auto m : file->meshes) {
        if (!m->instances.count) continue;
        s.instances += m->instances.count;
        s.vertices += m->num_vertices;
        s.faces += m->num_faces;
        s.triangles += m->num_triangles;
        s.uvSets += m->uv_sets.count;
        s.colorSets += m->color_sets.count;
        // Texture names are scoped to this mesh. Duplicate names cannot disambiguate a layer.
        std::map<std::string_view,const ufbx_vertex_vec2*> namedUV;
        for (auto& layer:m->uv_sets) if (layer.name.length) {
            auto name=std::string_view(layer.name.data,layer.name.length);
            auto entry=namedUV.emplace(name,&layer.vertex_uv);
            if (!entry.second) entry.first->second=nullptr;
        }
        // Count original polygon edges once per mesh, excluding triangulation
        // diagonals. A flat array avoids a tree allocation per distinct edge.
        std::vector<std::pair<uint32_t,uint32_t>> edges;
        edges.reserve(std::min<size_t>(m->num_indices,3000000));
        std::vector<uint32_t> indices(3*m->max_face_triangles);
        for (size_t f=0;f<m->faces.count;++f) {
            auto face=m->faces[f];
            for (uint32_t i=0; i<face.num_indices; ++i) {
                auto a = m->vertex_indices[face.index_begin+i];
                auto b = m->vertex_indices[face.index_begin+(i+1)%face.num_indices];
                if (a!=b) edges.push_back(std::minmax(a,b));
            }
            if (face.num_indices<3) continue;
            auto n = ufbx_triangulate_face(indices.data(),indices.size(),m,face);
            bool hasUV=false;
            for (auto node : m->instances) {
                Surface surface;
                surface.faceId=s.faces-m->num_faces+f+1;
                const auto* uvLayer=&m->vertex_uv;
                surface.colors=m->vertex_color.exists;
                size_t slot=m->face_material.count?m->face_material[f]:0;
                if (slot<node->materials.count) {
                    auto mat=node->materials[slot];
                    auto& base=mat->pbr.base_color;
                    auto& diffuse=mat->fbx.diffuse_color;
                    auto map=base.has_value?base:diffuse;
                    auto tex=base.texture?base.texture:diffuse.texture;
                    if (tex) {
                        surface.imageAlpha=alphaModes.at(mat->typed_id);
                        if (tex->uv_set.length) {
                            auto name=std::string_view(tex->uv_set.data,tex->uv_set.length);
                            auto it=namedUV.find(name);
                            if (it!=namedUV.end()) uvLayer=it->second;
                            else if (name!="default") uvLayer=nullptr;
                        }
                        if (uvLayer && uvLayer->exists) surface.texture=int(tex->typed_id);
                        else if (tex->uv_set.length) {
                            auto& label=s.textures.at(tex->typed_id).bindings;
                            if (label.compare(0,4,"[UV ")!=0) label="[UV missing/ambiguous] "+label;
                        }
                        surface.base={};
                    }
                    if (map.has_value) {
                        auto v=map.value_vec3;
                        surface.base={float(v.x),float(v.y),float(v.z),1};
                    }
                }
                surface.uv=uvLayer && uvLayer->exists;
                hasUV|=surface.uv;
                s.surfaces.insert(s.surfaces.end(),n,surface);
                // A mirrored instance reverses winding in world space. Keep each
                // corner's UV and color paired with its position, without mutating shared indices.
                const bool reflected=ufbx_matrix_determinant(&node->geometry_to_world)<0;
                for (size_t i=0; i<3*n; ++i) {
                    const auto corner=indices[reflected && i%3 ? i-i%3+(3-i%3) : i];
                    Attribute attr;
                    if (surface.uv) {
                        auto uv=(*uvLayer)[corner];
                        attr.u=float(uv.x);
                        attr.v=1-float(uv.y);
                    }
                    if (surface.colors) {
                        auto v=m->vertex_color[corner];
                        attr.color={float(v.x),float(v.y),float(v.z),float(v.w)};
                    }
                    s.attributes.push_back(attr);
                    auto p = ufbx_transform_position(&node->geometry_to_world,
                                                     m->vertex_position[corner]);
                    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
                        throw std::runtime_error("Invalid coordinates");
                    s.corners.push_back({p.x,p.y,p.z});
                    if (!batch && s.corners.size()<=600000)
                        s.bindings.push_back({node->typed_id,corner});
                }
            }
            if (n && hasUV) s.uvFaces.push_back(s.faces-m->num_faces+f+1);
        }
        std::sort(edges.begin(),edges.end());
        s.edges += size_t(std::unique(edges.begin(),edges.end())-edges.begin());
    }
    if (s.corners.empty()) throw std::runtime_error("No drawable FBX mesh");
    return s;
}

Scene loadFbx(const char* path,bool batch){return parseFbx(path,batch,nullptr,0);}
Scene loadFbxStream(const void* data,size_t size){
    if(!data||!size)throw std::invalid_argument("empty FBX");
    return parseFbx(nullptr,true,data,size);
}
