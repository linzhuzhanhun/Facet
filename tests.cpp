#include "scene.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#define CHECK(x) if (!(x)) { std::cerr << #x << '\n'; return 1; }
int main() {
    auto a=loadFbx("house.fbx");
    CHECK(a.up=="+Y" && a.metersPerUnit==0.01)
    CHECK(a.vertices==10 && a.edges==15 && a.faces==7 && a.triangles==16)
    CHECK(a.corners.size()==48 && a.instances==1 && a.materials==1)
    CHECK(a.textures.size()==1 && a.textures[0].path=="missing.png" && !a.textures[0].embedded)
    for (auto path:{"tiles.fbx","packed.fbx"}) {
        auto t=loadFbx(path);
        CHECK(t.textures.size()==2 && t.uvSets==1 && t.colorSets==1)
        CHECK(t.attributes.size()==48 && t.surfaces.size()==16)
        auto id=t.surfaces.front().texture;
        CHECK(id>=0 && t.textures[id].role=="Base")
        CHECK(t.textures[1-id].role=="Unknown")
        CHECK(t.textures[id].embedded==(std::string(path)=="packed.fbx"))
        CHECK(t.surfaces[0].uv && t.surfaces[0].colors)
    }
    auto b=loadFbx("z.fbx");
    CHECK(b.up=="+Z" && !b.metersPerUnit)
    auto height=[](const Scene& s) {
        auto r=std::minmax_element(s.corners.begin(),s.corners.end(),
                                  [](Point a,Point b){ return a.y<b.y; });
        return r.second->y-r.first->y;
    };
    CHECK(height(a)==200 && std::abs(height(b)-120)<1e-6)
    for (auto path : {"bad.fbx","absent.fbx"}) {
        try { loadFbx(path); return 1; } catch(const std::runtime_error&) {}
    }
}
