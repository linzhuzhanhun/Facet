#pragma once
#include "joints.h"
#include "../normals/source.h"
#include "../../vendor/ufbx.h"
#include <cmath>

namespace motion {
enum class Issue { None, Limit, Unsupported, Time, Evaluate, Invalid };
struct Range { double start=0,end=0,fps=0; };
inline const ufbx_scene* file(const Scene& s) {
    return static_cast<const ufbx_scene*>(s.source.get());
}
inline joints::Rig skeleton(const Scene& s) {
    joints::Rig rig;
    auto f=file(s);
    if(!f)return rig;
    auto add=[&](const ufbx_node* node) {
        if(!node || node->typed_id>=f->nodes.count || node->name.length>1024) {
            rig.incomplete=true;return;
        }
        auto p=node->node_to_world.cols[3];
        rig.add(node->typed_id,{p.x,p.y,p.z},std::string(node->name.data,node->name.length));
    };
    for(auto node:f->nodes)if(node->bone)add(node);
    for(auto skin:f->skin_deformers)for(auto cluster:skin->clusters)add(cluster->bone_node);
    rig.link([&](size_t& i){
        auto parent=f->nodes[i]->parent;
        if(!parent)return false;
        i=parent->typed_id;return true;
    });
    return rig;
}
inline Issue inspect(const Scene& s) {
    auto f=file(s);
    if(!f || !s.clips) return Issue::Time;
    if(s.bindings.size()!=s.corners.size() || s.corners.size()>600000 ||
       f->nodes.count>10000 || s.clips>256 || s.keys>2000000 || s.weights>2000000 ||
       s.vertices>500000) return Issue::Limit;
    if(f->blend_deformers.count || f->cache_deformers.count || f->constraints.count)
        return Issue::Unsupported;
    for(auto m:f->meshes) {
        if(!m->skin_deformers.count) continue;
        if(m->skin_deformers.count!=1 || m->instances.count!=1) return Issue::Unsupported;
        auto skin=m->skin_deformers[0];
        if(skin->skinning_method!=UFBX_SKINNING_METHOD_LINEAR || !skin->clusters.count ||
           !skin->weights.count) return Issue::Unsupported;
        for(auto c:skin->clusters) if(!c->bone_node) return Issue::Invalid;
        for(auto w:skin->weights) if(!std::isfinite(w.weight) || w.weight<0 ||
            w.cluster_index>=skin->clusters.count) return Issue::Invalid;
    }
    return Issue::None;
}
inline Range range(const Scene& s,size_t clip) {
    auto f=file(s);
    if(!f || clip>=f->anim_stacks.count) return {};
    auto a=f->anim_stacks[clip];
    if(!a->anim || !std::isfinite(a->time_begin) || !std::isfinite(a->time_end) ||
        !(a->time_end>a->time_begin) || a->time_end-a->time_begin>86400) return {};
    return {a->time_begin,a->time_end,f->settings.frames_per_second};
}
// Call inspect() once per document. Only publish the scratch buffer on success.
inline Issue sample(const Scene& s,size_t clip,double time,std::vector<Point>& scratch,
                    const joints::Rig* rig=nullptr,std::vector<Point>* origins=nullptr,
                    std::vector<Point>* normals=nullptr) {
    auto r=range(s,clip);
    if(!(r.end>r.start && time>=r.start && time<=r.end)) return Issue::Time;
    auto f=file(s);
    ufbx_evaluate_opts opt{};
    opt.evaluate_skinning=true;
    opt.temp_allocator.memory_limit=64u<<20;
    opt.result_allocator.memory_limit=128u<<20;
    std::unique_ptr<ufbx_scene,decltype(&ufbx_free_scene)> pose(
        ufbx_evaluate_scene(f,f->anim_stacks[clip]->anim,time,&opt,nullptr),ufbx_free_scene);
    if(!pose) return Issue::Evaluate;
    if(pose->nodes.count!=f->nodes.count || s.bindings.size()!=s.corners.size()) return Issue::Invalid;
    for(auto n:pose->nodes) if(n->mesh) {
        if(n->typed_id>=f->nodes.count) return Issue::Invalid;
        auto base=f->nodes[n->typed_id];
        auto det=ufbx_matrix_determinant(&n->geometry_to_world);
        if(!std::isfinite(det) || det==0 || (det<0)!=(ufbx_matrix_determinant(&base->geometry_to_world)<0)
           || n->visible!=base->visible) return Issue::Unsupported;
    }
    if(rig && origins && !rig->incomplete) {
        origins->resize(rig->list.size());
        for(size_t i=0;i<rig->list.size();i++) {
            auto id=rig->list[i].node;
            auto n=pose->nodes[id];
            if(n->element_id!=f->nodes[id]->element_id)return Issue::Invalid;
            auto p=n->node_to_world.cols[3];
            (*origins)[i]={p.x,p.y,p.z};
            if(!joints::Rig::finite((*origins)[i]))return Issue::Invalid;
        }
    }
    if(normals)cornerlines::collect(s,pose.get(),*normals);
    scratch.resize(s.bindings.size());
    for(size_t i=0;i<scratch.size();i++) {
        auto b=s.bindings[i];
        if(b.node>=pose->nodes.count) return Issue::Invalid;
        auto n=pose->nodes[b.node];
        auto m=n->mesh;
        if(!m || (m->skin_deformers.count && m->skinned_is_local)) return Issue::Invalid;
        auto& a=m->skinned_position;
        if(!a.exists || b.corner>=a.indices.count || a.indices[b.corner]>=a.values.count) return Issue::Invalid;
        auto p=a[b.corner];
        if(m->skinned_is_local) p=ufbx_transform_position(&n->geometry_to_world,p);
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)) return Issue::Invalid;
        scratch[i]={p.x,p.y,p.z};
    }
    return Issue::None;
}
}
