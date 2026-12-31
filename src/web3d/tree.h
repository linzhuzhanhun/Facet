#pragma once
#include "model.h"
#include <map>
#include <memory>
#include <set>
namespace web3d {
using Values=std::vector<double>;
inline void check(bool ok,Issue i=Issue::Syntax) {if(!ok) throw Error(i);}
struct Node {
    std::string type,id,use,slot;
    std::map<std::string,Values> fields;
    std::vector<const Node*> children;
    const Values& get(const std::string& name) const {
        static const Values none;
        auto i=fields.find(name);
        return i==fields.end()?none:i->second;
    }
    bool flag(const std::string& name) const {return get(name).empty() || get(name)[0]!=0;}
    const Node* child(const std::string& type) const {
        for(auto n:children) if(n->type==type) return n;
        return nullptr;
    }
};
struct Tree {
    std::vector<std::unique_ptr<Node>> arena;
    std::map<std::string,const Node*> defs;
    size_t numbers=0;
    double meters=1,angle=1;
    Node* make(std::string type);
    void attach(Node& parent,Node& child);
    void field(Node& n,const std::string& key,Values data);
};
Model evaluate(const Tree&,const Node&,bool);
}
