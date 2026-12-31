#pragma once
#include "../static3d/data.h"
#include <string>

namespace web3d {
enum class Issue {Syntax,Unsupported,Limit,Reference,Index,Geometry,XmlDisabled,Dimension};
struct Error:std::runtime_error {
    Issue issue;
    explicit Error(Issue i):std::runtime_error("Web3D"),issue(i){}
};
struct Corner {
    static3d::Color8 color{};
    static3d::Vec normal{};
    std::array<double,2> uv{};
    bool hasNormal=false,hasUV=false;
};
struct Instance {
    std::string name,type;
    size_t first=0,end=0,beginCorner=0,endCorner=0,vertices=0;
    static3d::Vec low{},high{};
    unsigned occurrence=0;
    bool mirrored=false,generated=false,uv=false,normals=false;
    bool colors=false,perVertex=false,material=false;
};
struct Model {
    std::vector<Instance> instances;
    static3d::Data mesh;
    std::vector<Corner> corners;
    double meters=1;
    unsigned shapes=0,reuses=0;
    bool normals=false,uvs=false;
};
Model parse(std::string text,bool xml);
Model load(const std::string& path,bool xml);
}
