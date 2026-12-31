#pragma once
#include "../transform/core.h"
#include "../../vendor/ufbx.h"

namespace cornerlines {
constexpr size_t limit=20000;
inline size_t stride(size_t n){return n ? 1+(n-1)/limit : 1;}
inline Point unit(Point p){
    double length=std::hypot(p.x,p.y,p.z);
    if(!std::isfinite(length)||length<=0)return {};
    return {p.x/length,p.y/length,p.z/length};
}
// The editable FBX root has linear part R*S. Direction uses R*S^-1.
struct Direction {
    placement::Mat rotation;
    placement::Vec scale;
    explicit Direction(const placement::Pose& pose):rotation(placement::xyz(pose.degrees)),scale(pose.scale){}
    Point operator()(Point p)const{
        auto v=placement::mul(rotation,{p.x/scale[0],p.y/scale[1],p.z/scale[2]});
        return unit({v[0],v[1],v[2]});
    }
};
inline Point normal(const ufbx_matrix& m,ufbx_vec3 v){
    auto det=ufbx_matrix_determinant(&m);
    if(!std::isfinite(det)||det==0)return {};
    auto invT=ufbx_matrix_for_normals(&m);
    auto n=ufbx_transform_direction(&invT,v);
    return unit({n.x,n.y,n.z});
}
// Use authored split normals, never the recomputed skinned_normal stream.
inline void collect(const Scene& s,const ufbx_scene* evaluated,std::vector<Point>& result){
    result.clear();
    auto source=static_cast<const ufbx_scene*>(s.source.get());
    if(!source||s.bindings.size()!=s.corners.size())return;
    size_t step=stride(s.corners.size());
    result.resize((s.corners.size()+step-1)/step);
    size_t work=1000000;
    for(size_t i=0;i<s.corners.size();i+=step){
        auto b=s.bindings[i];
        if(b.node>=source->nodes.count)continue;
        auto base=source->nodes[b.node];
        auto mesh=base->mesh;
        if(!mesh||mesh->generated_normals)continue;
        auto& attr=mesh->vertex_normal;
        if(!attr.exists||b.corner>=attr.indices.count||attr.indices[b.corner]>=attr.values.count)continue;
        auto node=base;
        if(evaluated){
            if(b.node>=evaluated->nodes.count)continue;
            node=evaluated->nodes[b.node];
            if(node->element_id!=base->element_id||!node->mesh)continue;
        }
        auto m=node->geometry_to_world;
        if(evaluated&&node->mesh->skin_deformers.count){
            auto skin=node->mesh->skin_deformers[0];
            if(b.corner>=mesh->vertex_indices.count)continue;
            auto v=mesh->vertex_indices[b.corner];
            if(v>=skin->vertices.count||skin->vertices[v].num_weights>work)continue;
            work-=skin->vertices[v].num_weights;
            m=ufbx_get_skin_vertex_matrix(skin,v,&node->geometry_to_world);
        }
        result[i/step]=normal(m,attr[b.corner]);
    }
}
}
