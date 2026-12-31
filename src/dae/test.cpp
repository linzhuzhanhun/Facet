#include "import.h"
#include <iostream>
#include <cmath>
#include <filesystem>
namespace fs=std::filesystem;
void check(bool ok){if(!ok)throw std::runtime_error("DAE test failed");}
bool near(double a,double b){return std::abs(a-b)<1e-5;}
bool same(Point a,Point b){return near(a.x,b.x)&&near(a.y,b.y)&&near(a.z,b.z);}
int main(int argc,char** argv) {
    if(argc<2)return 1;
    auto m=dae::load(argv[1]);
    auto& s=m.scene;
    check(s.instances==2 && s.faces==2 && s.triangles==2 && s.metersPerUnit==1);
    check(same(s.corners[0],{1,3,-2}) && same(s.corners[1],{1,3,-5}) && same(s.corners[2],{-1,3,-2}));
    check(same(s.corners[3],{5,3,-2}) && same(s.corners[4],{5,3,-3}));
    check(same(m.normals[0],{-1/std::sqrt(5.),2/std::sqrt(5.),0}));
    if(argc==2)return 0;
    auto path=[&](const char* file){return (fs::u8path(argv[2])/file).u8string();};
    auto a=obj::load(path("cube.obj")),b=dae::load(path("cube.dae"));
    check(b.scene.triangles==12 && b.scene.faces==6 && b.scene.textures.size()==1);
    check(b.scene.textures.front().path==a.scene.textures.front().path);
    for(size_t i=0;i<b.scene.corners.size();i++) {
        bool found=false;
        for(size_t j=0;j<a.scene.corners.size();j++) {
            auto& u=a.scene.attributes[j];auto& v=b.scene.attributes[i];
            auto& f=a.scene.surfaces[j/3];auto& g=b.scene.surfaces[i/3];
            if(same(a.scene.corners[j],b.scene.corners[i]) && same(a.normals[j],b.normals[i]) &&
                near(u.u,v.u) && near(u.v,v.v) && f.texture==g.texture &&
                (g.texture>=0 || (near(f.base.r,g.base.r)&&near(f.base.b,g.base.b))))found=true;
        }
        check(found);
    }
    for(auto file:{"bad.dae","doctype.dae","external.dae","controller.dae","parent.dae","unit.dae","truncated.dae"}) {
        check(fs::exists(path(file)));
        try{dae::load(path(file));}catch(const dae::Failure&){continue;}
        return 2;
    }
    std::cout<<"DAE transforms, geometry, normal, UV, materials and refusals passed\n";
}
