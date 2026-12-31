#include "static.h"
#include <chrono>
#include <iostream>
using namespace placement;
using namespace placement::fbxsave;
static void check(bool ok) {if(!ok) throw std::runtime_error("FBX roundtrip");}
static std::string bytes(fs::path f) {
    std::ifstream in(f,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),{}};
}
int main() {
    auto dir=fs::temp_directory_path()/("facet49-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(dir));
    auto src=dir/u8"静态 测试.fbx";
    fs::copy_file("samples/tiles.fbx",src);
    auto original=bytes(src);
    auto id=project::identify(src);
    auto a=loadFbx(src.u8string().c_str());
    Bounds box(a);
    Pose pose{{11,-22,33},{-17,46,92},{2,.7,1.1}};
    auto dst=save(src,id,box,pose);
    auto b=loadFbx(dst.u8string().c_str());
    auto exported=bytes(dst);
    auto begin=exported.find("  Properties70: {",exported.find(" Model:"));
    auto end=exported.find("  }\n",begin);
    check(begin!=original.npos && end!=original.npos && exported.substr(0,begin)+exported.substr(end+4)==original);
    check(a.metersPerUnit==b.metersPerUnit && a.vertices==b.vertices && a.faces==b.faces &&
          a.corners.size()==b.corners.size() && a.textures.size()==b.textures.size() &&
          a.materials==b.materials && a.uvFaces==b.uvFaces && a.uvSets==1 && a.colorSets==1);
    Map map(pose,box.center());
    for(size_t i=0;i<a.corners.size();i++) {
        auto expected=map.relative(a.corners[i]);
        auto p=b.corners[i],c=box.center();
        check(closeEnough(p.x-c.x,expected[0]) && closeEnough(p.y-c.y,expected[1]) && closeEnough(p.z-c.z,expected[2]));
        auto u=a.attributes[i],v=b.attributes[i];
        check(u.u==v.u && u.v==v.v && u.color.r==v.color.r && u.color.a==v.color.a);
        check(a.surfaces[i/3].texture==b.surfaces[i/3].texture);
    }
    for(size_t i=0;i<a.textures.size();i++)
        check(a.textures[i].path==b.textures[i].path && a.textures[i].bindings==b.textures[i].bindings);
    try {save(src,id,box,pose);check(false);} catch(Issue e){check(e==Issue::Exists);}
    check(bytes(dst)==exported && bytes(src)==original);
    auto instance=original;
    instance.insert(instance.find(" Material:")," Model: 10, \"Model::Other\", \"Mesh\" {\n }\n");
    instance.insert(instance.rfind('}')," C: \"OO\",1,10\n C: \"OO\",10,0\n");
    for(auto bad:{bytes("samples/rig.fbx"),bytes("samples/z.fbx"),exported,instance,
                  original.substr(0,120),std::string("Kaydara FBX Binary  ")+char(0)}) {
        try {transform(bad,box,pose);check(false);} catch(Issue) {}
    }
    std::ofstream(src)<<"changed";
    try {save(src,id,box,pose);check(false);} catch(Issue e){check(e==Issue::Source);}
    fs::remove(dst);fs::remove(src);fs::remove(dir);
    std::cout<<"roundtrip and refusals passed\n";
}
