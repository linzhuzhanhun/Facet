#pragma once
#include <array>
#include <stdexcept>
#include <string>
#include <vector>
#include <cstdint>

namespace svg {
enum class Issue { Syntax, Unsafe, Unsupported, Limit, Size, Empty, Render };
struct Error : std::runtime_error {
    Issue issue;
    int line;
    Error(Issue i=Issue::Syntax,int n=0):std::runtime_error("SVG"),issue(i),line(n){}
};
struct Point { double x=0,y=0; };
struct Bounds {double x0=0,y0=0,x1=0,y1=0;};
struct Paint {int rgb=-1; double alpha=1;};
struct Matrix {
    double a=1,b=0,c=0,d=1,x=0,y=0;
    Point operator()(Point p) const {return {a*p.x+c*p.y+x,b*p.x+d*p.y+y};}
    Matrix operator*(Matrix m) const;
};
struct Style {
    Matrix matrix;
    Paint fill{0},stroke;
    double width=1,miter=4;
    int cap=0,join=0;
    bool evenOdd=false;
};
struct Command {char op; Point p,q,r;};
struct Shape {Style style; std::vector<Command> path;};
struct Document {
    double width=0,height=0;
    bool inferred=false;
    Matrix page;
    Bounds bounds;
    unsigned groups=0,paths=0,commands=0;
    std::vector<Shape> shapes;
};
constexpr double mm=25.4/96;
struct Camera {
    double scale=1,x=0,y=0;
    Point local(Point p) const {return {(p.x-x)/scale,(p.y-y)/scale};}
    Point screen(Point p) const {return {p.x*scale+x,p.y*scale+y};}
    void zoom(Point at,double s) {
        auto p=local(at);
        scale=s; x=at.x-p.x*s; y=at.y-p.y*s;
    }
};
constexpr int width=960,height=450;
Document parse(const std::string&);
Document load(const std::string&);
std::vector<uint32_t> render(const Document&,Camera);
}
