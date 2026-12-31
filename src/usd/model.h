#pragma once
#include "../static3d/data.h"
#include <string>
#include <memory>
#include <atomic>

namespace usd {
enum class Issue {Limit=10,External,Invalid,Guard,Empty,Polygon,Curve,Stopped,Package,ImageBad,ImageType,Subset,Missing};
struct Error:std::runtime_error {
    Issue issue;
    explicit Error(Issue i):std::runtime_error("USD"),issue(i){}
};
struct Sample {
    std::array<float,3> normal{};
    std::array<float,2> st{};
    static3d::Color8 color{};
    unsigned flags=0;
};
struct Strand {unsigned first,count;bool closed;};
struct ImageData {
    unsigned width=0,height=0;
    bool alpha=false;
    std::vector<unsigned char> rgba;
    std::vector<unsigned char> channel(unsigned mode) const {
        if(mode>4 || (mode==4 && !alpha)) return {};
        auto pixels=rgba;
        for(size_t i=0;i<pixels.size();i+=4) {
            if(mode) pixels[i]=pixels[i+1]=pixels[i+2]=rgba[i+mode-1];
            pixels[i+3]=255;
        }
        return pixels;
    }
};
struct Link {
    unsigned image=127,channel=0;
    std::string mesh;
    unsigned group=0,reason=0,slot=0,s=0,t=0;
    std::array<double,6> matrix{};
    std::array<double,2> transform(const std::array<float,2>& uv) const {
        auto& a=matrix;
        return {a[0]*uv[0]+a[1]*uv[1]+a[4],a[2]*uv[0]+a[3]*uv[1]+a[5]};
    }
};
struct Range {
    size_t path,first,end,firstCorner;
    std::vector<unsigned> groups;
    std::vector<unsigned> faces; // Source face index per triangle within this prim.
    std::vector<std::array<float,2>> alternate;
    unsigned group(size_t triangle) const {return groups.empty()?0:groups[triangle-first];}
};
struct Model {
    std::vector<Range> ranges;
    std::vector<static3d::Vec> points,controls;
    std::vector<Strand> strands;
    bool empty() const {return mesh.triangles.empty() && points.empty() && controls.empty();}
    static3d::Data mesh;
    std::vector<Sample> corners;
    std::vector<std::string> paths;
    unsigned up=0,instances=0,skipped=0,hidden=0,meshes=0,cages=0,attributes=0;
    double meters=0;
    bool normalColors=false;
};
using Cancel=const std::atomic_bool*;
struct Session {
    struct Impl;
    std::unique_ptr<Impl> impl;
    double begin=0,end=0,rate=0;
    bool animated=false;
    std::vector<double> keys;
    std::vector<std::string> package;
    std::vector<ImageData> images;
    std::vector<Link> links;
    explicit Session(const std::string&,Cancel cancel=nullptr);
    ~Session();
    double step(double time,int direction) const;
    std::shared_ptr<Model> sample(double time,Cancel cancel=nullptr);
    size_t hits=0,reads=0; // accessed only by the reader thread
};
Model load(const std::string&);
}
