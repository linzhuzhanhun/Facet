#pragma once
#include "../motion/joints.h"
#include <array>
#include <stdexcept>

namespace gltf {
enum class Issue { Data,Limit,External,Extension,Layout,Animated,Image,Mode,Sampler };
struct Error:std::runtime_error {
    Issue reason;
    explicit Error(Issue r):std::runtime_error("glTF"),reason(r){}
};
enum Mode { Base,Normal,Occlusion,Roughness,Metallic,Count };
struct Map {int slot=-1,uv=0;};
struct Part {
    std::string name;
    RGBA factor;
    std::array<Map,Count> maps{};
    bool both=false;
    int sets=0;
};
struct Sampler {int s,t;bool nearest,external;};
using Bytes=std::vector<unsigned char>;
struct Input;
struct Segment {size_t node,primitive;bool reflected;};
struct Frame {std::vector<Point> points,normals,origins;};
struct Model {
    joints::Rig rig;
    std::shared_ptr<const Input> source;
    std::vector<Segment> segments;
    void sample(size_t clip,double seconds,Frame& frame) const;
    // Selected scene only. Each source primitive contributes once before instancing.
    struct Counts {size_t vertices=0,edges=0,triangles=0;} sourceCounts;
    Scene scene;
    std::vector<Bytes> images;
    std::vector<Sampler> samplers;
    std::vector<Part> parts;
    std::vector<unsigned> part;
    std::vector<Point> normals;
    std::vector<std::array<float,4>> uv;
    bool animation=false,alpha=false,extension=false,emissive=false;
    void select(Mode mode);
};
Model load(const std::string&);
}
