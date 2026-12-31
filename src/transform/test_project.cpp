#include "project.h"
#include <cassert>
using namespace placement;
using namespace placement::project;
int main(int argc,char** argv) {
    assert(argc==2);
    auto dir=fs::u8path(argv[1]);
    auto src=dir/u8"场 景.fbx";
    std::ofstream(src)<<"abc";
    auto id=identify(src);
    assert(id.bytes==3 && id.hash==0xe71fa2190541574bull);
    Scene scene;scene.corners={{-1,2,0},{3,4,20}};
    Bounds b(scene);
    auto prefix=header(src,id,.01,b);
    Pose p{{.12345678901234567,-0.,20},{-179.9,90,360000},{.001,1.23,100}};
    auto bytes=encode(prefix,p,b.span);
    auto f=save(src,bytes);
    assert(save(src,"broken")!=f && read(f,prefix,b.span)==p);
    auto reject=[&](fs::path name,std::string h) {
        try {read(name,h,b.span);assert(false);} catch(Error) {}
    };
    reject(f,header(src,id,1,b));
    reject(f,header(src,id,0,b));
    reject(f,header(dir/"other.fbx",id,.01,b));
    for(auto bad:{bytes.substr(0,bytes.size()-1),bytes+"junk",std::string(4097,'x'),
        prefix+"nan 1",prefix+"1e999",prefix+"0 0 0 0 0 0 0 1 1",std::string("Facet-Transform 2")})
        reject(save(src,bad),prefix);
    std::ofstream(src)<<"abd";assert(!(identify(src)==id));
    reject(f,header(src,identify(src),.01,b));
    fs::resize_file(src,256ull*1024*1024+1);
    assert(!identify(src).bytes);
    fs::remove(src);assert(!identify(src).bytes);
}
