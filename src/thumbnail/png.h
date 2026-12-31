#pragma once
#include "../new_file.h"
#include "../view.h"
#include <filesystem>
#include <cstdio>
#include <cerrno>
#include <cstring>

namespace thumb {
namespace fs=std::filesystem;
inline constexpr int side=512;
inline constexpr Color background{49,54,62,255};
enum class Style { White, Material, Vertex };
enum class Result {Ok,Exists,Invalid,Render,Write};

inline bool extension(const fs::path& file,std::string ext) {
    auto suffix=file.extension().u8string();
    for(char& c:suffix) if(c>='A' && c<='Z') c=char(c+32);
    return suffix==ext && !file.stem().empty();
}
inline Result saveNew(const fs::path& file,const unsigned char* bytes,int size) {
    // Exclusive creation, even for dangling symlinks or a concurrent export.
    FILE* stream=output::createNew(file);
    if(!stream) return errno==EEXIST?Result::Exists:Result::Write;
    bool ok=std::fwrite(bytes,1,size,stream)==size_t(size);
    if(std::fclose(stream)!=0) ok=false;
    if(!ok) {
        std::error_code ec;
        fs::remove(file,ec);
        return Result::Write;
    }
    return Result::Ok;
}

// Bound the actual projected corners in the same normalized space used by View.
inline Camera3D frame(const std::vector<Vector3>& points,Vector3 direction) {
    Vector3 d=Vector3Normalize(direction);
    auto right=Vector3Normalize(Vector3CrossProduct({0,1,0},d));
    auto up=Vector3CrossProduct(d,right);
    float x0=INFINITY,x1=-INFINITY,y0=INFINITY,y1=-INFINITY;
    for(auto p:points) {
        float x=Vector3DotProduct(p,right),y=Vector3DotProduct(p,up);
        if(!std::isfinite(x) || !std::isfinite(y)) throw std::runtime_error("bounds");
        x0=std::min(x0,x);x1=std::max(x1,x);
        y0=std::min(y0,y);y1=std::max(y1,y);
    }
    float span=std::max(x1-x0,y1-y0);
    auto target=Vector3Add(Vector3Scale(right,.5f*(x0+x1)),Vector3Scale(up,.5f*(y0+y1)));
    return {Vector3Add(target,Vector3Scale(d,3)),target,up,span/.86f,CAMERA_ORTHOGRAPHIC};
}

struct Target {
    RenderTexture2D value=LoadRenderTexture(2*side,2*side);
    ~Target(){if(value.id) UnloadRenderTexture(value);}
};
struct Pixels {
    Image value;
    ~Pixels(){if(value.data) UnloadImage(value);}
};
// Flip GL rows while reducing 2x2 coverage. Empty pixels never darken straight RGB.
inline bool resolve(Image image,bool transparent,std::vector<Color>& out) {
    if(!image.data || image.format!=PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 ||
       image.width!=side*2 || image.height!=side*2) return false;
    auto src=static_cast<const unsigned char*>(image.data);
    unsigned covered=0;
    for(int y=0;y<side;++y) for(int x=0;x<side;++x) {
        unsigned n=0,r=0,g=0,b=0; // n is summed alpha, RGB is premultiplied
        for(int j=0;j<2;++j) for(int i=0;i<2;++i) {
            auto v=src+4*((2*(side-1-y)+j)*2*side+2*x+i);
            if(v[3]) {n+=v[3];r+=v[0];g+=v[1];b+=v[2];}
        }
        covered+=n;
        unsigned denom=transparent?std::max(1u,n):1020u;
        auto channel=[&](unsigned sum,unsigned bg) {
            return uint8_t(std::min(255u,(255*sum+(transparent?0:(1020-n)*bg)+denom/2)/denom));
        };
        out[y*side+x]={channel(r,background.r),channel(g,background.g),channel(b,background.b),
                       uint8_t(transparent?(n+2)/4:255)};
    }
    return covered>0;
}
inline Result drawPixels(const Scene& scene,const View& view,bool transparent,
                         Style style,maps::Bank& bank,std::vector<Color>& pixels) {
    if(style==Style::Vertex && !scene.colorSets) return Result::Render;
    if(style==Style::Material && std::any_of(scene.surfaces.begin(),scene.surfaces.end(),
        [](const Surface& f){return f.texture>=0;})) {
        bank.ensureCoverage();
        if(!bank.coverage.id) return Result::Render;
    }
    Target target;
    if(!IsRenderTextureValid(target.value)) return Result::Render;
    pixels.resize(side*side);
    Controls fixed;
    fixed.white=style==Style::White;fixed.vertex=style==Style::Vertex;fixed.both=true;fixed.human=Reference::Off;
    for(Vector3 d:{Vector3{.65f,.45f,1},Vector3{-1,.65f,.25f},Vector3{.25f,1,-.8f}}) {
        auto camera=frame(view.points,d);
        if(!(camera.fovy>1e-5f)) continue;
        BeginTextureMode(target.value);
        ClearBackground(BLANK);
        BeginMode3D(camera);
        // Accumulate premultiplied RGB and coverage independently on clear black.
        rlSetBlendFactorsSeparate(RL_SRC_ALPHA,RL_ONE_MINUS_SRC_ALPHA,RL_ONE,
                                  RL_ONE_MINUS_SRC_ALPHA,RL_FUNC_ADD,RL_FUNC_ADD);
        BeginBlendMode(BLEND_CUSTOM_SEPARATE);
        view.draw(scene,fixed,bank,true);
        EndBlendMode();
        EndMode3D();
        EndTextureMode();
        Pixels readback{LoadImageFromTexture(target.value.texture)};
        if(!resolve(readback.value,transparent,pixels)) continue;
        return Result::Ok;
    }
    return Result::Render;
}
inline Result encodeNew(const fs::path& path,std::vector<Color>& pixels) {
    Image image{pixels.data(),side,side,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    int size=0;
    std::unique_ptr<unsigned char,decltype(&MemFree)> png(ExportImageToMemory(image,".png",&size),MemFree);
    if(!png || size<33 || std::memcmp(png.get(),"\211PNG\r\n\032\n",8)) return Result::Render;
    return saveNew(path,png.get(),size);
}
inline Result render(const Scene& scene,const View& view,const fs::path& path,bool transparent,
                     Style style,maps::Bank& bank) {
    if(!extension(path,".png")) return Result::Invalid;
    if(fs::exists(path)) return Result::Exists;
    std::vector<Color> pixels;
    auto status=drawPixels(scene,view,transparent,style,bank,pixels);
    if(status!=Result::Ok)return status;
    return encodeNew(path,pixels);
}
}
