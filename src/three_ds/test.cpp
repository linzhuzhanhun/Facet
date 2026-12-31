#include "import.h"
#include <filesystem>
#include <cmath>
#include <iostream>
void check(bool v){if(!v)throw std::runtime_error("3DS comparison failed");}
int main(int argc,char** argv){
    if(argc<2)return 1;
    auto path=[&](const char* name){return (std::filesystem::u8path(argv[1])/name).u8string();};
    for(auto name:{"editor.3ds","local.3ds","parent.3ds"}) {
        auto m=three_ds::load(path(name));
        auto& s=m.scene;
        check(s.faces==1 && !s.metersPerUnit && s.up=="+Y");
        double x=name[0]=='e'?10:name[0]=='p'?25:20;
        check(s.corners[0].x==x && s.corners[1].x==x+2 && s.corners[2].y==2 && s.corners[2].z==-4);
        check(s.surfaces[0].base.g==1 && m.parts[0].material=="green");
    }
    for(auto bad:{"short.3ds","overflow.3ds","badindex.3ds","nan.3ds","unsafe.3ds","multi.3ds",
                  "hole.3ds","self.3ds","rotation.3ds","duplicate.3ds","zero.3ds"}) {
        check(std::filesystem::is_regular_file(path(bad)));
        try{three_ds::load(path(bad));}catch(const three_ds::Error&){continue;}
        std::cerr<<bad<<std::endl;return 2;
    }
    if(argc>2) {
        auto m=three_ds::load(path("cube.3ds")),ref=obj::load(path("back.obj"));
        auto& a=m.scene;auto& b=ref.scene;
        check(a.instances==2 && a.triangles==12 && a.corners.size()==b.corners.size());
        check(a.textures.size()==1 && a.textures[0].path==b.textures.at(0).path);
        for(size_t i=0;i<a.corners.size();i++) {
            auto x=a.corners[i],y=b.corners[i];
            check(x.x==y.x && x.y==y.y && x.z==y.z);
            check(a.attributes[i].u==b.attributes[i].u && a.attributes[i].v==b.attributes[i].v);
            auto f=a.surfaces[i/3],g=b.surfaces[i/3];
            check(f.texture==g.texture && std::abs(f.base.r-g.base.r)<1e-5 &&
                  std::abs(f.base.g-g.base.g)<1e-5 && std::abs(f.base.b-g.base.b)<1e-5);
        }
    }
    std::cout<<"3DS checks passed\n";
}
