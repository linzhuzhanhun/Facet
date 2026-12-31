#pragma once
#include "../static3d/data.h"
#include <string>

namespace cad {
using Vec=static3d::Vec;
struct Part {
    static3d::Data mesh;
    std::vector<int> faceRGB; // per triangle, -1 inherits occurrence colour
    Vec low{},high{};
    int solids=0,shells=0,degenerate=0;
    double deflection=0;
};
struct Node {
    std::string label,definition;
    int depth=0,end=0,part=-1,rgb=-1;
    Vec low{},high{};
    double matrix[3][4]{};
    bool mirrored=false,visible=true;
    Vec world(Vec p) const {
        Vec q{};
        for (int i=0;i<3;++i)
            q[i]=matrix[i][0]*p[0]+matrix[i][1]*p[1]+matrix[i][2]*p[2]+matrix[i][3];
        return q;
    }
};
struct Model {
    std::vector<Part> parts;
    std::vector<Node> nodes; // preorder, each subtree is [index,end)
    Vec low{},high{};
    std::string sourceUnit;
    const char* format="";
    int roots=0,transferred=0,solids=0,shells=0,degenerate=0,instances=0,faces=0,triangles=0;
    bool incomplete=false;
    void show(int id,bool value) {
        for (int i=id;i<nodes[id].end;++i) nodes[i].visible=value;
        for (int i=id-1;i>=0;--i) if (nodes[i].end>id) {
            nodes[i].visible=false;
            for (int k=i+1;k<nodes[i].end;k=nodes[k].end)
                nodes[i].visible|=nodes[k].visible;
        }
    }
};
enum class Problem {Disabled,Read,Limit,Transfer,Mesh,External};
struct Error : std::runtime_error {
    Problem reason;
    explicit Error(Problem p):std::runtime_error("CAD"),reason(p){}
};
inline bool accepts(const std::string& ext) {
    return ext==".step" || ext==".stp" || ext==".iges" || ext==".igs";
}
Model load(const std::string& file);
}
