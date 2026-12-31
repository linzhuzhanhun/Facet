#pragma once
#include "inspect.h"
#include <raylib.h>
#include <raymath.h>
#include <memory>

namespace cad {
// One cache per View. Its model, transforms and normalization frame are immutable.
// Store exactly the render vertices, with the cut edge indexed before depth bias.
struct Section {
    struct Face {
        Vector3 p[4];
        float light;
        int rgb;
        int count,edge;
    };
    struct Range {size_t begin=0,end=0; bool ready=false,visible=false;};
    static constexpr size_t maxFaces=(56u<<20)/sizeof(Face);
    static constexpr size_t maxVertices=(6u<<20)/sizeof(Vec);
    std::unique_ptr<Face[]> data;
    std::unique_ptr<Vec[]> scratch;
    size_t capacity=0,used=0,vertices=0;
    std::vector<Range> ranges;
    Plane key;
    bool stable=false;

    void begin(const Model& m,Plane plane) {
        stable=false;
        if (plane.axis<0) {
            if(key.axis>=0) *this=Section{};
            return;
        }
        bool changed=key.axis!=plane.axis || key.value!=plane.value || key.reverse!=plane.reverse
                     || ranges.size()!=m.nodes.size();
        ranges.resize(m.nodes.size());
        for(size_t i=0;i<ranges.size();++i)
            changed|=ranges[i].visible!=m.nodes[i].visible;
        if(changed) {
            key=plane;
            used=0;
            for(size_t i=0;i<ranges.size();++i) ranges[i]={0,0,false,m.nodes[i].visible};
            return;
        }
        // Don't allocate or populate while the plane is moving.
        if(!data) {
            capacity=std::min<size_t>(m.triangles,maxFaces);
            data.reset(new(std::nothrow) Face[capacity]);
            if(!data) capacity=0;
        }
        stable=true;
    }

    template<class Normalize,class Emit>
    void render(size_t id,const Node& n,const Part& part,Plane plane,Normalize normalize,Emit emit) {
        Range* range=stable?&ranges[id]:nullptr;
        if(range && range->ready) {
            for(size_t i=range->begin;i<range->end;++i) emit(data[i]);
            return;
        }
        const auto& mesh=part.mesh;
        size_t first=used;
        bool save=range && mesh.triangles.size()<=capacity-used;
        if(plane.axis>=0 && plane.side(plane.reverse?n.low:n.high)<=0) plane.axis=-1;
        // Transform indexed vertices once per occurrence, with a streaming fallback.
        size_t count=mesh.vertices.size();
        bool indexed=count<=maxVertices && count<mesh.triangles.size()*3;
        if(indexed && count>vertices) {
            vertices=std::min(maxVertices,std::max(count,vertices*2));
            scratch.reset(new(std::nothrow) Vec[vertices]);
            if(!scratch) vertices=0;
        }
        indexed&=scratch!=nullptr;
        if(indexed)
            for(size_t j=0;j<count;++j) scratch[j]=n.world(mesh.vertices[j].p);
        for(size_t i=0;i<mesh.triangles.size();++i) {
            Triangle tri;
            if(indexed) {
                auto ids=mesh.triangles[i];
                if(n.mirrored) std::swap(ids[1],ids[2]);
                tri={scratch[ids[0]],scratch[ids[1]],scratch[ids[2]]};
            } else tri=triangle(n,part,i);
            // Classify untouched triangles without running the polygon clipper.
            Polygon poly;
            int outside=0;
            if(plane.axis>=0) {
                for(auto& v:tri) outside+=plane.side(v)>0;
                if(outside==3) continue;
            }
            if(outside) {
                poly=clip(tri,plane);
                if(poly.count<3) continue;
            } else {
                poly.count=3;
                std::copy(tri.begin(),tri.end(),poly.p);
            }
            Face face{};
            face.count=poly.count;
            face.edge=poly.edge;
            face.rgb=part.faceRGB[i]>=0?part.faceRGB[i]:n.rgb;
            auto p=face.p;
            for(int j=0;j<poly.count;++j) p[j]=normalize(poly.p[j]);
            auto normal=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(p[1],p[0]),Vector3Subtract(p[2],p[0])));
            face.light=.54f+.46f*std::abs(Vector3DotProduct(normal,{.36f,.8f,.46f}));
            if(save) data[used++]=face;
            emit(face);
        }
        if(save) *range={first,used,true,true};
    }
};
}
