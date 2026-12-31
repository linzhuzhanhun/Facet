#include "../scene.h"
#include <iostream>
#include <iomanip>
// Exact fixture layout: each source quad expands to two triangles per instance.
int main(int argc,char** argv) {
    if(argc!=2) return 2;
    auto s=loadFbx(argv[1]);
    std::cout<<std::setprecision(12);
    std::cout<<"scene "<<s.up<<' '<<s.metersPerUnit.value_or(0)<<' '<<s.instances<<' '<<s.uvSets<<' '<<s.materials<<' '<<s.textures.size()<<'\n';
    if(!s.instances || s.faces!=6 || s.triangles!=12 || s.corners.size()!=36*s.instances) return 1;
    for(auto& t:s.textures) std::cout<<"map "<<t.role<<' '<<t.bindings<<' '<<t.path<<'\n';
    for(size_t i=0;i<s.corners.size();++i) {
        auto p=s.corners[i];auto a=s.attributes.at(i);auto f=s.surfaces.at(i/3);
        if(!f.uv || f.faceId!=1+i/(6*s.instances)) return 1;
        std::cout<<"v "<<(i/6)%s.instances<<' '<<f.faceId<<' '<<p.x<<' '<<p.y<<' '<<p.z<<' '<<a.u<<' '<<1-a.v<<' '<<f.texture<<'\n';
    }
}
