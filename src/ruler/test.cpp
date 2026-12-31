#include "core.h"
#include <stdexcept>
#include <iostream>
void check(bool v){if(!v)throw std::runtime_error("surface ruler");}
int main(){
    using namespace ruler;
    Pair p;
    p.add({0,0,0});p.add({.375f,.5f,0});
    check(delta(p.a,p.b,8,false).length()==5);
    auto v=delta(p.a,p.b,8,true);
    check(v.x==3&&v.y==0&&v.z==4);
    check(delta({0,0,0},{0,0,-.5f},8,true).y==4);
    check(std::abs(delta(p.a,p.b,.08,false).length()-.05)<1e-10);
    p.undo();check(p.count==1);p.undo();p.undo();check(!p.count);
    Hit hit{{{0,0,5},{0,0,-1}},1,.1,10};
    auto offer=[&](float z,bool back,bool both,bool uncertain=false){
        float a=back?1:-1;
        hit.offer({a,-1,z},{-a,-1,z},{0,1,z},both,uncertain);
    };
    offer(-6,false,false);offer(4.99f,false,false);offer(2,true,false);check(!hit.found);
    offer(0,false,false);offer(2,false,false);offer(1,false,false);check(hit.point.z==2);
    offer(3,true,true,true);check(hit.point.z==3&&hit.ambiguous);
    offer(4,false,false);check(!hit.ambiguous&&hit.point.z==4);
    std::cout<<"3-4-5, units, print axes, clipping, occlusion, culling and undo passed\n";
}
