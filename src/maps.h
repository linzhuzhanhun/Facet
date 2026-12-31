#pragma once
#include "scene.h"
#include "thumbnail/budget.h"
#include <raylib.h>
#include <rlgl.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <cctype>
#include <cmath>

inline unsigned char byteValue(float x) {
    return std::isfinite(x)?(unsigned char)(std::clamp(x,0.f,1.f)*255+.5f):0;
}
inline Color channel(Color c,int mode) {
    if (mode==0) return c;
    unsigned char values[]={0,c.r,c.g,c.b,c.a};
    auto v=values[mode];
    return {v,v,v,255};
}
inline Color colorOf(RGBA v) {
    return {byteValue(v.r),byteValue(v.g),byteValue(v.b),byteValue(v.a)};
}
namespace maps {
namespace fs=std::filesystem;
struct Item {
    std::string state;
    Texture2D texture{};
};
inline Item decode(const TextureInfo& t,const fs::path& root,thumb::Budget* budget=nullptr) {
    constexpr size_t limit=64*1024*1024;
    auto path=t.path;
    std::replace(path.begin(),path.end(),'\\','/');
    auto bytes=t.bytes;
    size_t size=t.size;
    std::vector<unsigned char> buffer;
    if (!t.embedded) {
        if (path.empty()) return {"No file"};
        if (path.front()=='/' || path.find(':')!=std::string::npos ||
            path.find('\0')!=std::string::npos) return {"Blocked path"};
        auto rel=fs::u8path(path).lexically_normal();
        fs::path local=root;
        for (const auto& part:rel) {
            if (part=="..") return {"Outside folder"};
            local/=part;
            if (fs::is_symlink(local)) return {"Blocked link"};
        }
        if (!fs::is_regular_file(local)) return {"Missing"};
        size=fs::file_size(local);
        if (!size || size>limit || (budget && size>budget->bytes)) return {"Empty / too large"};
        buffer.resize(size);
        if (!std::ifstream(local,std::ios::binary).read((char*)buffer.data(),size))
            return {"Read failed"};
        bytes=buffer.data();
    }
    if (!size || size>limit || (budget && size>budget->bytes)) return {"Empty / too large"};
    auto ext=fs::u8path(path).extension().u8string();
    for (auto& c:ext) c=char(std::tolower((unsigned char)c));
    if (size>=8 && bytes[0]==137 && bytes[1]=='P' && bytes[2]=='N' && bytes[3]=='G') ext=".png";
    if (size>=2 && bytes[0]==255 && bytes[1]==216) ext=".jpg";
    if (ext!=".png" && ext!=".jpg" && ext!=".jpeg" && ext!=".bmp" && ext!=".tga")
        return {"Unsupported"};
    if(budget && !budget->allow(bytes,size,ext)) return {"Empty / too large"};
    auto image=LoadImageFromMemory(ext.c_str(),bytes,(int)size);
    if (!image.data) return {"Decode failed"};
    auto tex=LoadTextureFromImage(image);
    UnloadImage(image);
    if (!tex.id) return {"GPU error"};
    SetTextureFilter(tex,TEXTURE_FILTER_BILINEAR);
    return {t.embedded?"Embedded":"Local",tex};
}
struct Bank {
    std::vector<Item> items;
    Texture2D preview{};
    Shader coverage{};
    bool displayCoverage=false;
    int cached=-1,mode=-1;
    Bank(const Scene& s,const char* file,thumb::Budget* budget=nullptr) {
        auto root=fs::u8path(file).parent_path();
        items.reserve(s.textures.size());
        for (auto& t:s.textures) {
            try { items.push_back(decode(t,root,budget)); }
            catch (const fs::filesystem_error&) { items.push_back({"Path error"}); }
        }
        if (std::any_of(s.surfaces.begin(),s.surfaces.end(),[](const Surface& f){
            return f.texture>=0 && f.imageAlpha!=ImageAlpha::Legacy;
        })) {ensureCoverage();displayCoverage=coverage.id!=0;}
    }
    void ensureCoverage() {
        if (!coverage.id) {
            // Only used during material display. Vertex alpha encodes the per-face
            // policy, so shared images stay untouched for channel inspection.
            coverage=LoadShaderFromMemory(nullptr,R"glsl(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
out vec4 finalColor;
void main() {
    vec4 pixel=texture(texture0,fragTexCoord);
    if (fragColor.a<0.25) pixel.a=1.0;
    else if (fragColor.a<0.75 && pixel.a==0.0) discard;
    finalColor=vec4(pixel.rgb*fragColor.rgb,pixel.a);
}
)glsl");
            if (coverage.id==rlGetShaderIdDefault()) coverage={};
        }
    }
    Bank(const Bank&)=delete;
    ~Bank() {
        if (coverage.id) UnloadShader(coverage);
        for (auto& i:items) if (i.texture.id) UnloadTexture(i.texture);
        if (preview.id) UnloadTexture(preview);
    }
    Texture2D image(int index,int ch) {
        auto original=items.at(index).texture;
        if (!ch || !original.id) return original;
        if (index==cached && mode==ch) return preview;
        if (preview.id) UnloadTexture(preview);
        preview={};
        auto im=LoadImageFromTexture(original);
        if (!im.data) return {};
        ImageFormat(&im,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        auto pixels=(Color*)im.data;
        for (size_t i=0;i<size_t(im.width)*im.height;++i) pixels[i]=channel(pixels[i],ch);
        preview=LoadTextureFromImage(im);
        UnloadImage(im);
        cached=index;
        mode=ch;
        return preview;
    }
};
}
