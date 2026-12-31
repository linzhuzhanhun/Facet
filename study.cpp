#include "scene.h"
#include <iostream>
#include <set>
#include <stdexcept>
#define CHECK(x) if (!(x)) { std::cerr << #x << '\n'; return 1; }
int main() {
    auto s=loadFbx(u8"材质测试/小屋.fbx");
    std::set<int> ids;
    for (auto& f:s.surfaces) ids.insert(f.texture);
    std::cout<<s.materials<<" materials, "<<ids.size()<<" assigned maps\n";
    for (auto& t:s.textures) std::cout<<t.path<<" "<<t.role<<" "<<t.bindings<<" "<<t.size<<"\n";
    CHECK(s.materials==2 && ids.size()==2 && !ids.count(-1))
    CHECK(s.uvSets==1 && s.textures.size()==8)
    auto& packed=s.textures[3];
    CHECK(packed.role.find("AO")!=std::string::npos && packed.role.find("Metal")!=std::string::npos)
    CHECK(packed.role.find("Roughness")!=std::string::npos && s.textures[2].role=="Normal")
    CHECK(s.textures[7].embedded && s.textures[6].role=="Unknown")
    CHECK(s.textures[1].bindings=="Roof.DiffuseColor" && s.textures[0].role=="Base")
    CHECK(s.up=="+Y" && s.metersPerUnit==.01)
    std::set<size_t> faces;
    for (auto& f:s.surfaces) if (f.uv) faces.insert(f.faceId);
    CHECK(faces.size()==7 && s.uvFaces.size()==7)
    auto rig=loadFbx("rig.fbx");
    for (auto& link:rig.hierarchy) std::cout<<link<<"\n";
    for (auto& action:rig.actions) std::cout<<action.name<<" "<<action.seconds<<"\n";
    std::cout<<rig.clusters<<" clusters "<<rig.weights<<" weights "<<rig.keys<<" keys\n";
    CHECK(rig.bones==2 && rig.hierarchy.size()==2 && rig.hierarchy[1]=="Root > Tip")
    CHECK(rig.skins==1 && rig.clusters==2 && rig.weights==10)
    CHECK(rig.keys==2 && rig.clips==1 && rig.actions[0].name=="Tilt" && rig.actions[0].seconds==1)
}
