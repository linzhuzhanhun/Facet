#include "inspect.h"
#include <iostream>
using namespace cad;
#define CHECK(t) do { if (!(t)) throw std::runtime_error(#t); } while (0)
bool close(double a,double b){return std::abs(a-b)<1e-7;}
int main(int argc,char** argv) {
    CHECK(argc==2);
    auto m=load(argv[1]);
    Sight front{{10,8,50},{0,0,-1}};
    auto upper=pick(m,front);
    CHECK(upper.id==5 && close(upper.point[2],28));
    CHECK(pick(m,{{10,8,-50},{0,0,1}}).id==2);
    CHECK(pick(m,{{40,22,50},{0,0,-1}}).id==-1);
    CHECK(pick(m,{{45,25,50},{0,0,-1}}).id==6);
    CHECK(pick(m,{{10,8,50},{0,0,-1},0,20}).id==-1);
    m.show(4,false);
    auto lower=pick(m,front);
    CHECK(lower.id==2 && close(lower.point[2],8));
    m.show(1,false);
    CHECK(pick(m,front).id==-1);
    m.show(0,true);
    CHECK(pick(m,front,{2,14,false}).id==2);
    CHECK(pick(m,front,{2,14,true}).id==5);
    CHECK(close(pick(m,front,{2,24,false}).point[2],20)); // open cut, no artificial face
    CHECK(pick(m,front,{0,9,false}).id==-1);
    Measure ruler;
    ruler.add(lower); ruler.add({});
    CHECK(ruler.count==1);
    ruler.add(upper);
    CHECK(close(ruler.length(),20) && close(ruler.delta()[2],20));
    ruler.add({2,{1,2,3}}); ruler.add({6,{4,-2,15}});
    CHECK(close(ruler.length(),13) && ruler.delta()[1]==-4);
    auto& n=m.nodes[6];
    // Mirror the rotated occurrence in its own world X extent.
    for (auto& x:n.matrix[0]) x=-x;
    n.matrix[0][3]+=n.low[0]+n.high[0];
    n.mirrored=!n.mirrored;
    auto hit=pick(m,{{45,25,50},{0,0,-1}});
    CHECK(hit.id==6 && close(hit.point[2],28));
    auto t=triangle(n,m.parts[n.part],0);
    auto normal=cross(diff(t[1],t[0]),diff(t[2],t[0]));
    CHECK(dot(normal,diff(t[0],{47,18,24}))>0);
    Triangle tri{{{-1,0,0},{1,0,0},{-1,2,0}}};
    auto quad=clip(tri,{0,0,false});
    CHECK(quad.count==4 && quad.edge>=0);
    CHECK(close(quad.p[quad.edge][0],0) && close(quad.p[(quad.edge+1)%4][0],0));
    CHECK(clip(tri,{0,0,true}).count==3);
    CHECK(clip(tri,{1,1,false}).count==4);
    CHECK(clip(tri,{2,0,false}).edge==-1);
    CHECK(clip(tri,{0,-2,false}).count==0);
    CHECK(clip(tri,{}).count==3);
    CHECK(m.parts[0].mesh.triangles.size()==12);
}
