#pragma once
#include "../scene.h"
#include <stdexcept>
namespace obj {
enum class Problem { Syntax, Polygon, Limit, Unsafe, Unsupported };
struct Failure:std::runtime_error {
    Problem reason;
    int line;
    bool mtl;
    Failure(Problem p,int n,bool m):std::runtime_error("OBJ"),reason(p),line(n),mtl(m){}
};
struct Part {std::string object,group,material;};
struct Model {
    Scene scene;
    std::vector<Part> parts;
    std::vector<unsigned> part; // per original face
    std::vector<Point> normals;
    std::vector<int> normalMap; // per triangle
    bool missing=false,ignored=false,noUV=false,opacity=false;
};
Model load(const std::string&);
}
