#pragma once
#include "view.h"
#include "transform/core.h"
#include <memory>
#include <type_traits>
#include <cstddef>
#if defined(PLATFORM_DESKTOP) && defined(GRAPHICS_API_OPENGL_33) && __has_include(<GLFW/glfw3.h>)
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#define FACET_STATIC_GL
#endif

// Owned by one FBX document. Never sort surfaces: texture changes split runs
// in source order, including translucent and explicitly masked triangles.
class StaticSurface {
#ifdef FACET_STATIC_GL
    struct Vertex {Vector3 p;float u,v;Color rgba;};
    struct Plain {Vector3 p;Color rgba;};
    static_assert(sizeof(Vertex)==24 && sizeof(Plain)==16);
    struct Run {unsigned texture;int first,count;};
    static constexpr size_t chunk=3*8192, maxRuns=2048;
    std::vector<Run> runs;
    unsigned vao=0,vbo=0;
    bool blocked=false;
    struct Key {
        placement::Pose pose;
        float light;
        bool both,coverage;
        bool operator==(const Key& b)const{
            return pose==b.pose&&light==b.light&&both==b.both&&coverage==b.coverage;
        }
    };
    Key baked{},last{};
    bool pending=false;
    void release(){
        if(vao)rlUnloadVertexArray(vao);
        if(vbo)rlUnloadVertexBuffer(vbo);
        vao=vbo=0;
        runs.clear();
    }
    template<class V> bool build(const Scene& s,const maps::Bank& bank,const View& view,Key key){
        // A nonzero GL name alone does not guarantee storage was allocated.
        using Query=void(APIENTRY *)(unsigned,unsigned,int*);
        auto query=reinterpret_cast<Query>(glfwGetProcAddress("glGetBufferParameteriv"));
        if(!query)return false;
        auto tmp=std::make_unique<V[]>(chunk);
        runs.reserve(maxRuns);
        release();
        int bytes=int(view.points.size()*sizeof(V));
        vao=rlLoadVertexArray();
        if(!vao||!rlEnableVertexArray(vao))return false;
        vbo=rlLoadVertexBuffer(nullptr,bytes,false);
        int allocated=0;
        if(vbo)query(0x8892,0x8764,&allocated); // GL_ARRAY_BUFFER, GL_BUFFER_SIZE
        if(allocated!=bytes)return false;
        auto attribute=[](int loc,int n,int type,int offset){
            rlSetVertexAttribute(loc,n,type,type==RL_UNSIGNED_BYTE,sizeof(V),offset);
            rlEnableVertexAttribute(loc);
        };
        attribute(RL_DEFAULT_SHADER_ATTRIB_LOCATION_POSITION,3,RL_FLOAT,offsetof(V,p));
        if constexpr(std::is_same_v<V,Vertex>)
            attribute(RL_DEFAULT_SHADER_ATTRIB_LOCATION_TEXCOORD,2,RL_FLOAT,offsetof(V,u));
        attribute(RL_DEFAULT_SHADER_ATTRIB_LOCATION_COLOR,4,RL_UNSIGNED_BYTE,offsetof(V,rgba));
        Controls ctl;ctl.light=key.light;
        auto light=View::lightDirection(ctl);
        for(size_t start=0;start<view.points.size();start+=chunk){
            auto count=std::min(chunk,view.points.size()-start);
            for(size_t i=start;i<start+count;i+=3){
                auto& face=s.surfaces[i/3];
                unsigned id=face.uv&&face.texture>=0?bank.items.at(face.texture).texture.id:0;
                auto dot=Vector3DotProduct(view.faceNormal(i),light);
                Color color=View::tint(colorOf(face.base),View::brightness(dot,key.both));
                if(key.coverage&&id)View::coverageAlpha(color,face,false);
                unsigned texture=id?id:rlGetTextureIdDefault();
                if(runs.empty()||runs.back().texture!=texture){
                    if(runs.size()==maxRuns)return false;
                    runs.push_back({texture,int(i),0});
                }
                runs.back().count+=3;
                for(int j=0;j<3;j++){
                    if constexpr(std::is_same_v<V,Vertex>){
                        auto& a=s.attributes[i+j];
                        tmp[i-start+j]={view.points[i+j],a.u,a.v,color};
                    }else tmp[i-start+j]={view.points[i+j],color};
                }
            }
            rlUpdateVertexBuffer(vbo,tmp.get(),int(count*sizeof(V)),int(start*sizeof(V)));
        }
        baked=key;
        return true;
    }
public:
    StaticSurface()=default;
    StaticSurface(const StaticSurface&)=delete;
    ~StaticSurface(){release();}
    bool draw(const Scene& s,const Controls& c,const maps::Bank& bank,const View& v,const placement::Pose& pose){
        if(blocked||s.clips||s.skins||v.points.size()<150000||v.points.size()>3000000||
           c.white||c.vertex||c.uv||c.wire||c.normals)return false;
        Key key{pose,c.light,c.both,bank.displayCoverage&&bank.coverage.id};
        if(!vao||!(baked==key)){
            // Avoid rebuilding on each drag tick or delaying the first frame.
            if(!pending||!(last==key)){last=key;pending=true;return false;}
            rlDrawRenderBatchActive();
            bool ok=false;
            try{
                // With no texture entries every face samples the white 1x1 default.
                // The original corner attributes remain available for UV inspection.
                ok=bank.items.empty()?build<Plain>(s,bank,v,key):build<Vertex>(s,bank,v,key);
            }catch(const std::bad_alloc&){}
            rlDisableVertexArray();rlDisableVertexBuffer();
            if(!ok){release();blocked=true;return false;}
            pending=false;
        }
        rlDrawRenderBatchActive();
        if(!rlEnableVertexArray(vao))return false;
        if(c.both)rlDisableBackfaceCulling();
        auto shader=key.coverage?bank.coverage:Shader{rlGetShaderIdDefault(),rlGetShaderLocsDefault()};
        rlEnableShader(shader.id);
        rlSetUniformMatrix(shader.locs[RL_SHADER_LOC_MATRIX_MVP],
                           MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection()));
        float white[]={1,1,1,1};
        int unit=0;
        rlSetUniform(shader.locs[RL_SHADER_LOC_COLOR_DIFFUSE],white,RL_SHADER_UNIFORM_VEC4,1);
        rlSetUniform(shader.locs[RL_SHADER_LOC_MAP_DIFFUSE],&unit,RL_SHADER_UNIFORM_INT,1);
        rlActiveTextureSlot(0);
        for(auto& run:runs){
            rlEnableTexture(run.texture);
            rlDrawVertexArray(run.first,run.count);
        }
        rlDisableTexture();rlDisableVertexArray();rlDisableShader();
        if(c.both)rlEnableBackfaceCulling();
        return true;
    }
#else
public:
    bool draw(const Scene&,const Controls&,const maps::Bank&,const View&,const placement::Pose&){return false;}
#endif
};
