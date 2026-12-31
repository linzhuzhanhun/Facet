#include "binding.h"
#include <filesystem>
#include <iostream>
using namespace fbxmaps;
static void require(bool v){if(!v)throw std::runtime_error("FBX maps mismatch");}
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    auto read=[&](const char* name){
        auto path=(std::filesystem::u8path(argv[1])/name).u8string();
        return loadFbx(path.c_str());
    };
    Layer l;
    auto a=read("maps.fbx");
    for(auto r:{Normal,AO,Roughness,Metal}) {
        l.resolve(a,r);
        require(l.slots.size()==16 && !l.unbound && !l.unsupported);
        for(auto slot:l.slots)require(slot>=0);
        for(auto p:l.uv)require(p[0]==((r==Normal||r==Roughness)?.75f:.25f) && p[1]==.5f);
    }
    for(auto name:{"absent.fbx","duplicate.fbx","conflict.fbx"}) {
        l.resolve(read(name),Normal);
        require(l.unsupported==16);
    }
    for(auto role:{Normal,AO}){
        l.resolve(read("unbound.fbx"),role);
        require(l.unbound==16);
    }
    auto b=read("mixed.fbx");
    l.resolve(b,Normal);
    require(l.slots.size()==12 && l.unbound==2 && !l.unsupported);
    for(auto slot:l.slots)if(slot>=0)require(b.textures.at(slot).embedded);
    a.bindings.clear();
    try {l.resolve(a,Normal);return 1;}catch(const std::length_error&){}
    std::cout<<"FBX maps: binding, UV, ambiguity, mixed materials and guard passed\n";
}
