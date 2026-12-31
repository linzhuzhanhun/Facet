#pragma once
#include <algorithm>
#include <istream>
#include <stdexcept>
#include <vector>

namespace gcode {
struct Point { double x=0,y=0,z=0; };
struct Move { Point to; };
struct Box {
    Point low{},high{};
    void include(Point v) {
        low={std::min(low.x,v.x),std::min(low.y,v.y),std::min(low.z,v.z)};
        high={std::max(high.x,v.x),std::max(high.y,v.y),std::max(high.z,v.z)};
    }
};
struct Index {
    static constexpr int block=256;
    std::vector<int> ids;
    std::vector<Box> bounds;
    void add(int id,Point from,Point to) {
        if (ids.size()%block==0) bounds.push_back({from,from});
        ids.push_back(id);
        bounds.back().include(from);
        bounds.back().include(to);
    }
};
enum class Reason { Syntax, Duplicate, Limit, Command, Parameter, Arc, Plane };
struct Issue { int line; Reason reason; int next; };
struct Layer { double z; int begin; bool planar; };
struct Path {
    std::vector<Move> moves;
    Index extrusion,travel;
    Point from(int i) const {return i?moves[i-1].to:Point{};}
    int layerAt(int id) const {
        auto it=std::upper_bound(layers.begin(),layers.end(),id,
            [](int i,const Layer& l){return i<l.begin;});
        return std::max(0,int(it-layers.begin())-1);
    }
    std::vector<Layer> layers;
    std::vector<Issue> issues;
    Point low,high;
    int deposits=0, malformed=0, unsupported=0;
};
Path parse(std::istream&);

struct Selection {
    int first=0,last=0;
    bool travel=true,deposit=true;
    void all(const Path& p) {first=0; last=std::max(0,int(p.layers.size())-1);}
    void step(const Path& p,int delta,bool extend) {
        if (p.layers.empty()) return;
        int end=int(p.layers.size())-1;
        if (extend) last=std::clamp(last+delta,first,end);
        else first=last=std::clamp((delta>0?first:last)+delta,0,end);
    }
};
struct Range {int first=0,end=0;};
struct Summary : Box {
    Range orange,blue;
    int extrusions=0,travels=0;
    void update(const Path& p,const Selection& s) {
        *this={};
        int begin=p.layers.empty()?0:p.layers[s.first].begin;
        int end=s.last+1<int(p.layers.size())?p.layers[s.last+1].begin:int(p.moves.size());
        bool empty=true;
        auto select=[&](const Index& index) {
            auto& ids=index.ids;
            auto lower=[&](int key){return int(std::lower_bound(ids.begin(),ids.end(),key)-ids.begin());};
            Range r{lower(begin),lower(end)};
            if (empty && r.first<r.end) {
                low=high=p.from(ids[r.first]);
                empty=false;
            }
            // Merge full blocks, inspecting only the two partial edges.
            for (int i=r.first;i<r.end;) {
                if (i%Index::block==0 && i+Index::block<=r.end) {
                    auto& b=index.bounds[i/Index::block];
                    include(b.low);
                    include(b.high);
                    i+=Index::block;
                } else {
                    int id=ids[i++];
                    include(p.from(id));
                    include(p.moves[id].to);
                }
            }
            return r;
        };
        if (s.deposit) orange=select(p.extrusion);
        if (s.travel) blue=select(p.travel);
        extrusions=orange.end-orange.first;
        travels=blue.end-blue.first;
    }
};
}
