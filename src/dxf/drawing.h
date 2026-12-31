#pragma once
#include <algorithm>
#include <cmath>
#include <istream>
#include <stdexcept>
#include <string>
#include <vector>

namespace dxf {
struct Point {
    double x=0,y=0;
    Point operator+(Point b) const {return {x+b.x,y+b.y};}
    Point operator-(Point b) const {return {x-b.x,y-b.y};}
    Point operator*(double s) const {return {x*s,y*s};}
};
inline double distance(Point a,Point b) {return std::hypot(a.x-b.x,a.y-b.y);}
struct Bounds {
    Point low,high;
    bool empty=true;
    void add(Point p) {
        if (empty) {low=high=p; empty=false;}
        low={std::min(low.x,p.x),std::min(low.y,p.y)};
        high={std::max(high.x,p.x),std::max(high.y,p.y)};
    }
};
struct Layer {std::string name; int rgb=0xffffff; bool visible=true;};
struct Segment {Point a,b; int rgb; double width=0;};
struct Group {
    std::vector<int> layers;
    std::vector<Segment> lines;
    std::vector<Point> snaps;
    Bounds box;
    std::vector<Point> text;
};
struct Failure:std::runtime_error {
    int line;
    Failure(int n,const char* reason):std::runtime_error(reason),line(n){}
};
struct Drawing {
    int units=0,skipped=0,instances=0,paper=0,segments=0;
    bool approximate=false,simplified=false;
    int placeholders=0;
    std::vector<std::string> warnings;
    std::vector<Layer> layers;
    std::vector<Group> groups;
    bool visible(const Group& g) const {
        for (int i:g.layers) if (!layers[i].visible) return false;
        return true;
    }
    Bounds bounds(bool all=false) const {
        Bounds b;
        for (auto& g:groups) if (!g.box.empty && (all || visible(g))) {
            b.add(g.box.low); b.add(g.box.high);
        }
        return b;
    }
};
Drawing parse(std::istream&);
inline const char* unit(int n) {
    switch(n) {
    case 1:return "in"; case 2:return "ft"; case 3:return "mi";
    case 4:return "mm"; case 5:return "cm"; case 6:return "m";
    case 7:return "km"; case 9:return "mil"; case 10:return "yd";
    case 14:return "dm"; default:return "?";
    }
}
}
