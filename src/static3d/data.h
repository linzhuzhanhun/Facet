#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <istream>
#include <stdexcept>
#include <vector>

namespace static3d {
constexpr unsigned maxPoints=1000000,maxTriangles=1000000;
enum class Problem { Data,Limit,Layout,XyzLayout,Polygon,Index,Color,Unsupported,Missing3MF,MissingAMF,MissingZip };
struct Error : std::runtime_error {
    Problem reason;
    int line;
    Error(Problem why,int n):std::runtime_error("static import"),reason(why),line(n){}
};
using Vec=std::array<double,3>;
using Color8=std::array<unsigned char,4>;
struct Vertex { Vec p; Color8 color{150,206,226,255}; };
struct Data {
    std::vector<Vertex> vertices;
    std::vector<std::array<unsigned,3>> triangles;
    Vec low{},high{};
    unsigned faces=0;
    bool colored=false;
    const char* format="";
    void add(Vertex v,int line) {
        if (vertices.size()>=maxPoints) throw Error(Problem::Limit,line);
        if (vertices.empty()) low=high=v.p;
        for (int i=0;i<3;++i) {
            if (!std::isfinite(v.p[i]) || std::abs(v.p[i])>1e12) throw Error(Problem::Data,line);
            low[i]=std::min(low[i],v.p[i]);
            high[i]=std::max(high[i],v.p[i]);
        }
        vertices.push_back(v);
    }
};
// Caller validates 3..128 indices and charges the quadratic work budget.
void polygon(Data&,const unsigned*,unsigned,size_t&,int);
Data off(std::istream&);
Data xyz(std::istream&,bool rgb=false);
Data pcd(std::istream&);
Data amf(std::istream&);
Data threeMF(std::istream&);
Data stl(std::istream&);
Data ply(std::istream&);
}
