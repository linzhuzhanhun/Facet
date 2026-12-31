#include "model.h"
#include "../measure.h"
#include <filesystem>
#include <chrono>
#include <fstream>
#include <cmath>
#include <iostream>
namespace fs=std::filesystem;
static void check(bool ok) {if(!ok) throw std::runtime_error("OBJ check failed");}
int main(int argc,char** argv) {
    if(argc==2) {
        auto m=obj::load(argv[1]);
        auto& s=m.scene;
        Bounds box(s);
        check(box.hi.x-box.lo.x==2 && box.height()==2 && box.hi.z-box.lo.z==2 && box.reference(s)==0);
        check(s.vertices==8 && s.edges==12 && s.faces==6 && s.triangles==12 && s.uvFaces.size()==6 &&
            s.materials==2 && s.textures.size()==1 && s.textures[0].path==u8"色 卡.png");
        check(s.surfaces.front().texture==0 && s.surfaces.back().texture<0 &&
            s.surfaces.back().base.b==1 && s.surfaces.back().base.r==0);
        std::cout<<"Blender OBJ groups and materials passed\n";
        return 0;
    }
    auto dir=fs::temp_directory_path()/("facet-obj-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(dir));
    fs::create_directory(dir/"data");
    auto file=dir/"sample.obj";
    std::string vertices="v 0 0 0 1 0 0\nv 2 0 0 0 1 0\nv 2 2 0 0 0 1\nv 1 1 0 1 1 1\nv 0 2 0 1 0 0\n";
    std::ofstream(dir/"data"/"mat.mtl")<<"newmtl Red\nKd 1 0 0\nd 0.5\nmap_Kd a b.png\nmap_Bump height.png\nnorm explicit.png\n";
    std::ofstream(file)<<vertices<<"mtllib data/mat.mtl\no Obj\ng A B\nusemtl Red\n"
        "vt 0 0\nvt 1 0\nvt 1 1\nvt .5 .5\nvt 0 1\nvn 0 0 2\n"
        "f -5/1/-1 -4/2/-1 -3/3/-1 -2/4/-1 -1/5/-1\ng C\nusemtl Missing\nf 1//1 2//1 3//1\n";
    auto m=obj::load(file.u8string());
    auto& s=m.scene;
    check(s.triangles==4 && s.edges==6 && s.faces==2 && s.uvFaces.size()==1 && s.textures.size()==2 &&
        s.textures[0].path=="data/a b.png" && m.normalMap[0]==1 && m.ignored && m.missing &&
        s.surfaces[0].base.a==.5 && s.surfaces[0].colors && m.parts[0].group=="A B" &&
        m.parts[1].object=="Obj" && !s.surfaces[3].uv);
    double area=0;
    for(int i=0;i<9;i+=3) {
        auto a=s.corners[i],b=s.corners[i+1],c=s.corners[i+2];
        area+=.5*((b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x));
        for(int j=i;j<i+3;j++) check(s.attributes[j].u==s.corners[j].x/2 &&
            s.attributes[j].v==1-s.corners[j].y/2 && m.normals[j].z==1);
    }
    check(area==3);
    auto reject=[&](std::string line) {
        std::ofstream(file)<<vertices<<line<<"\nf 1 2 3\n";
        try {obj::load(file.u8string());} catch(const obj::Failure&) {return;}
        throw std::runtime_error(line);
    };
    for(auto line:{"f 0 2 3","f -6 2 3","f 1/1 2 3","f 1 3 2 5","v nan 2 3","mtllib ../x",
                   "mtllib C:/x","mtllib /x","mtllib https://x","call cmd","f 1 2 2","vn 0 0 0"}) reject(line);
    reject(std::string(9000,'x'));
    std::ofstream(dir/"data"/"bad.mtl")<<"newmtl bad\nmap_Kd ../escape.png\n";
    reject("mtllib data/bad.mtl");
#ifndef _WIN32
    fs::create_directory_symlink(dir/"data",dir/"alias");
    reject("mtllib alias/mat.mtl");
#endif
    fs::remove_all(dir);
    std::cout<<"concave OBJ, attributes, MTL, invalid input and unsafe paths passed\n";
}
