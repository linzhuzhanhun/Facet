#pragma once
#include "scene.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

struct Bounds {
    Point lo,hi;
    double span;
    explicit Bounds(const Scene& scene) {
        if (scene.corners.empty()) throw std::runtime_error("No geometry");
        lo=hi=scene.corners.front();
        for (auto p:scene.corners) {
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        span=std::max({hi.x-lo.x,hi.y-lo.y,hi.z-lo.z});
        if (!(span>0 && std::isfinite(span))) throw std::runtime_error("Invalid bounds");
    }
    double height() const { return hi.y-lo.y; }
    double reference(const Scene& s) const {
        if (!s.metersPerUnit || s.up=="?") return 0;
        return 1.8 / *s.metersPerUnit / span;
    }
    Point center() const {
        return {lo.x+(hi.x-lo.x)/2,lo.y+height()/2,lo.z+(hi.z-lo.z)/2};
    }
};
