#pragma once
#include "../static3d/data.h"
#include <memory>
#include <string>

namespace abc {
enum class Problem {Disabled,Read,Limit,Schema,Curve,Index,Attribute,Polygon};
struct Error:std::runtime_error {
    Problem reason;
    explicit Error(Problem p):std::runtime_error("Alembic"),reason(p){}
};
struct Corner {
    std::array<float,3> normal{};
    std::array<float,2> uv{};
    bool hasNormal=false,hasUV=false;
};
struct Bounds {
    static3d::Vec low{},high{};
    bool empty=true;
    void add(static3d::Vec p) {
        if(empty) low=high=p;
        empty=false;
        for(int k=0;k<3;++k) {
            low[k]=std::min(low[k],p[k]);
            high[k]=std::max(high[k],p[k]);
        }
    }
};
struct Strand {unsigned first,count; bool closed;};
struct Frame {
    Bounds bounds;
    std::vector<static3d::Vec> points,controls;
    std::vector<Strand> strands;
    unsigned unsupported=0;
    static3d::Data mesh;
    std::vector<Corner> corners;
    unsigned positions=0,meshes=0,normals=0,uvs=0;
};
struct Archive {
    struct Impl;
    std::shared_ptr<Impl> impl;
    std::vector<double> times;
    std::vector<std::string> paths;
    unsigned skipped=0;
    explicit Archive(const std::string&);
    Frame sample(size_t) const;
};
}
