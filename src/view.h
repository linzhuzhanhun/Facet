#pragma once
#include "measure.h"
#include <array>
#include "maps.h"
#include "input.h"
#include <rlgl.h>

struct SurfacePreview {
    const std::vector<Point>& normals;
    const std::vector<int>* rawMaps=nullptr;
    const std::vector<unsigned char>* doubleSided=nullptr;
    bool tintVertices=false;
    const std::vector<std::array<float,2>>* rawUV=nullptr;
    Shader rawShader{};
};
struct View {
    Bounds bounds;
    std::vector<Vector3> points;
    explicit View(const Scene& scene):bounds(scene) {
        points.reserve(scene.corners.size());
        auto c=bounds.center();
        for (auto p:scene.corners)
            points.push_back({float((p.x-c.x)/bounds.span),float((p.y-c.y)/bounds.span),
                              float((p.z-c.z)/bounds.span)});
    }
    Vector3 faceNormal(size_t i) const {
        return Vector3Normalize(Vector3CrossProduct(Vector3Subtract(points[i+1],points[i]),
                                                    Vector3Subtract(points[i+2],points[i])));
    }
    static Vector3 lightDirection(const Controls& c){
        return {.8f*sinf(c.light),.6f,.8f*cosf(c.light)};
    }
    static float brightness(float dot,bool both){
        return .48f+.52f*(both?fabsf(dot):std::max(0.f,dot));
    }
    static Color tint(Color base,float shade){
        return ColorTint(base,ColorFromNormalized({shade,shade,shade,1}));
    }
    static void coverageAlpha(Color& c,const Surface& face,bool thumbnail){
        if(thumbnail || face.imageAlpha==ImageAlpha::Opaque)c.a=0;
        if(face.imageAlpha==ImageAlpha::Connected)c.a=128;
    }
    void draw(const Scene& scene,const Controls& ctl,const maps::Bank& bank,bool thumbnail=false,const SurfacePreview* preview=nullptr) const {
        if (ctl.both) { rlDrawRenderBatchActive(); rlDisableBackfaceCulling(); }
        const bool inspectMap=preview && preview->rawShader.id && !ctl.white && !ctl.vertex;
        const bool coverage=!inspectMap && (thumbnail || bank.displayCoverage) && bank.coverage.id && !ctl.white && !ctl.vertex;
        if(inspectMap)BeginShaderMode(preview->rawShader);
        if (coverage) BeginShaderMode(bank.coverage);
        bool twoSided=ctl.both;
        Vector3 light=lightDirection(ctl);
        for (size_t i=0;i<points.size();i+=3) {
            const auto& face=scene.surfaces[i/3];
            bool requested=ctl.both || (preview && preview->doubleSided && (*preview->doubleSided)[i/3]);
            if(twoSided!=requested) {
                rlDrawRenderBatchActive();
                if(requested) rlDisableBackfaceCulling();else rlEnableBackfaceCulling();
                twoSided=requested;
            }
            float dot=Vector3DotProduct(faceNormal(i),light);
            float shade=brightness(dot,twoSided);
            auto base=ctl.white?RAYWHITE:colorOf(face.base);
            bool paint=ctl.vertex && face.colors;
            unsigned id=0;
            if (!ctl.white && !ctl.vertex && face.uv && face.texture>=0)
                id=bank.items.at(face.texture).texture.id;
            bool raw=preview && preview->rawMaps && !ctl.white && !ctl.vertex;
            if(raw) {
                int slot=(*preview->rawMaps)[i/3];
                id=(face.uv || preview->rawUV) && slot>=0?bank.items.at(slot).texture.id:0;
                base=id?WHITE:DARKGRAY;
            }
            bool selected=ctl.uv && !scene.uvFaces.empty() && face.faceId==scene.uvFaces.at(ctl.face);
            if (selected) id=0;
            rlSetTexture(id?id:rlGetTextureIdDefault());
            rlBegin(RL_QUADS); // Match raylib textured batches with a degenerate fourth vertex.
            for (int vertex=0;vertex<4;++vertex) {
                int k=std::min(vertex,2);
                auto p=points[i+k];
                auto& attr=scene.attributes[i+k];
                if(raw) shade=1;
                else if(preview && !preview->rawUV) {
                    auto n=preview->normals[i+k];
                    float d=n.x||n.y||n.z ? float(n.x*light.x+n.y*light.y+n.z*light.z):dot;
                    shade=brightness(d,twoSided);
                }
                auto c=paint?channel(colorOf(attr.color),ctl.vertexChannel):
                       ctl.vertex?Color{84,84,84,255}:tint(base,shade);
                if(preview && preview->tintVertices && !raw && !ctl.white && !ctl.vertex && face.colors)
                    c=ColorTint(c,colorOf(attr.color));
                if (selected) {
                    c={255,166,61,255};
                }
                if (thumbnail && ctl.vertex) c.a=255;
                if(coverage && id)coverageAlpha(c,face,thumbnail);
                rlColor4ub(c.r,c.g,c.b,c.a);
                if(raw && preview->rawUV) {
                    auto st=(*preview->rawUV)[i+k];
                    rlTexCoord2f(st[0],st[1]);
                } else rlTexCoord2f(attr.u,attr.v);
                rlVertex3f(p.x,p.y,p.z);
            }
            rlEnd();
        }
        rlSetTexture(0);
        rlDrawRenderBatchActive();
        if (coverage || inspectMap) EndShaderMode();
        if (twoSided) rlEnableBackfaceCulling();
        if (ctl.normals) {
            for (size_t i=0;i<points.size();i+=3) {
                auto mid=Vector3Scale(Vector3Add(points[i],Vector3Add(points[i+1],points[i+2])),1.f/3);
                DrawLine3D(mid,Vector3Add(mid,Vector3Scale(faceNormal(i),.07f)),{98,255,182,255});
            }
        }
        if (ctl.wire) {
            for (size_t i=0;i<points.size();i+=3)
                for (int vertex=0;vertex<4;++vertex) {
                int k=std::min(vertex,2);
                    auto lift=[&](Vector3 v){return Vector3Lerp(v,ctl.camera().position,.001f);};
                    DrawLine3D(lift(points[i+k]),lift(points[i+(k+1)%3]),{26,40,50,255});
                }
        }
    }
};
