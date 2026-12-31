#pragma once
#include "../scene.h"
#include <cmath>
#include <map>
namespace joints {
struct Joint {
    size_t node;
    int parent;
    Point rest;
    std::string name;
};
struct Rig {
    std::vector<Joint> list;
    bool incomplete=false;
    std::map<size_t,int> index;
    void add(size_t node,Point origin,std::string name) {
        if(index.count(node))return;
        if(list.size()>=10000 || !finite(origin)){incomplete=true;return;}
        index.emplace(node,int(list.size()));
        list.push_back({node,-1,origin,std::move(name)});
    }
    static bool finite(Point p) {
        return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);
    }
    // Skip non-joint helpers only in the drawing. World matrices still include them.
    template<class Parent> void link(Parent parent) {
        if(incomplete)return;
        for(auto& joint:list) {
            size_t node=joint.node;
            for(int depth=0;parent(node);depth++) {
                if(depth>=128){incomplete=true;return;}
                auto it=index.find(node);
                if(it!=index.end()){joint.parent=it->second;break;}
            }
        }
    }
};
}
