#pragma once
#include "drawing.h"

namespace dxf {
struct Camera {
    static constexpr Point origin{362,302};
    Point center{};
    double scale=1;
    Point screen(Point p) const {
        auto v=(p-center)*scale;
        return {origin.x+v.x,origin.y-v.y};
    }
    Point world(Point p) const {
        return center+Point{p.x-origin.x,origin.y-p.y}*(1/scale);
    }
    void fit(const Drawing& d) {
        auto b=d.bounds();
        if (b.empty) b=d.bounds(true);
        center=(b.low+b.high)*.5;
        scale=1/std::max({(b.high.x-b.low.x)/650,(b.high.y-b.low.y)/402,1e-9});
    }
    void zoom(Point cursor,double wheel) {
        Point anchor=world(cursor);
        scale=std::clamp(scale*std::pow(1.2,wheel),1e-11,1e10);
        center=center+(anchor-world(cursor));
    }
    void pan(Point delta) {center=center+Point{-delta.x,delta.y}*(1/scale);}
    Point snap(const Drawing& d,Point cursor,bool& found) const {
        double best=10;
        Point result=world(cursor);
        found=false;
        for (auto& g:d.groups) if (d.visible(g)) for (auto p:g.snaps) {
            auto q=screen(p);
            double dx=std::abs(q.x-cursor.x),dy=std::abs(q.y-cursor.y);
            if (dx>best || dy>best) continue;
            double r=std::hypot(dx,dy);
            if (r<best) {best=r; result=p; found=true;}
        }
        return result;
    }
};
}
