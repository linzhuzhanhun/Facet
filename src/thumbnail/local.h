#pragma once
#include <iostream>
#include "png.h"
namespace thumb {
bool leaf(const std::string&);
bool localFolder();
bool localRead(const std::string&,size_t,std::vector<unsigned char>&);

// Convert only explicit base maps to owned in-memory data. No filesystem
// lookup by Bank, including for unused material slots.
inline bool bindLocal(Scene& s,std::vector<std::vector<unsigned char>>& blobs){
    if(s.textures.size()>128)return false;
    blobs.resize(s.textures.size());
    std::vector<bool> used(blobs.size());
    bool any=false;
    for(auto& f:s.surfaces)if(f.texture>=0){
        if(!f.uv)return false;
        used.at(f.texture)=true;
        any=true;
    }
    size_t left=16u<<20;
    for(size_t i=0;i<used.size();++i){
        auto& t=s.textures[i];
        if(!used[i]){t={};t.embedded=true;continue;}
        if(t.unresolvedOpacity)return false;
        if(!t.embedded){
            if(!leaf(t.path))return false;
            auto p=fs::u8path(t.path);
            if(!(extension(p,".png")||extension(p,".jpg")||extension(p,".jpeg")||extension(p,".bmp")) ||
               !localRead(t.path,left,blobs[i]))return false;
            t.bytes=blobs[i].data();t.size=blobs[i].size();t.embedded=true;
        }
        if(!t.bytes || t.size<8 || t.size>left)return false;
        left-=t.size;
        if(!std::memcmp(t.bytes,"BM",2)){
            // Only classic uncompressed 24-bit BGR with padded scanlines.
            if(t.size<54 || !extension(fs::u8path(t.path),".bmp"))return false;
            auto le=[&](int i){
                auto p=t.bytes+i;
                return p[0]|(unsigned(p[1])<<8)|(unsigned(p[2])<<16)|(unsigned(p[3])<<24);
            };
            unsigned w=le(18),h=le(22);
            if(h>>31)h=0u-h;
            if(!w||!h||w>8192||h>8192||le(2)!=t.size||le(10)!=54||le(14)!=40||
               le(26)!=0x180001||le(30)!=0)return false;
            unsigned size=((3*w+3)&~3u)*h;
            if(size+54!=t.size || (le(34)&&le(34)!=size))return false;
            t.path="memory.bmp"; // decoder hint only, embedded=true
        }else{
            if(std::memcmp(t.bytes,"\211PNG\r\n\032\n",8) && std::memcmp(t.bytes,"\xff\xd8\xff",3))return false;
            t.path.clear();
        }
    }
    return any;
}

inline Result localThumbnail(const std::string& model,const std::string& outputName,bool alpha){
    if(!leaf(model)||!leaf(outputName)||!extension(fs::u8path(model),".fbx")||
       !extension(fs::u8path(outputName),".png")||!localFolder())return Result::Invalid;
    std::vector<unsigned char> data;
    if(!localRead(model,24u<<20,data))return Result::Invalid;
    std::vector<std::vector<unsigned char>> blobs;
    auto scene=loadFbxStream(data.data(),data.size());
    View view(scene);
    std::vector<Color> pixels;
    bool textured=false;
    if(bindLocal(scene,blobs)){
        Budget limits{16u<<20,8u<<20};
        maps::Bank bank(scene,"",&limits);
        bool complete=true;
        for(auto& f:scene.surfaces)if(f.texture>=0&&!bank.items.at(f.texture).texture.id)complete=false;
        textured=complete && drawPixels(scene,view,alpha,Style::Material,bank,pixels)==Result::Ok;
    }
    if(!textured){
        Scene empty;
        maps::Bank white(empty,"");
        if(drawPixels(scene,view,alpha,Style::White,white,pixels)!=Result::Ok)return Result::Render;
    }
    auto result=encodeNew(fs::u8path(outputName),pixels);
    if(result==Result::Ok)std::cerr<<(textured?"本地材质":"白模回退")<<'\n';
    return result;
}
}
