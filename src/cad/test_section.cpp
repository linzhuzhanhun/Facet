// Standalone, no window. Link facet_cad with raylib headers, pass samples/fixture.step.
#include "section.h"
#include <iostream>
using namespace cad;
static void check(bool ok) {
    if(!ok) throw std::runtime_error("section mismatch");
}
int main(int argc,char** argv) {
    if(argc!=2) return 1;
    auto m=cad::load(argv[1]);
    auto it=std::find_if(m.nodes.begin(),m.nodes.end(),[&](auto& n){
        return n.part>=0 && m.parts[n.part].mesh.faces==3;
    });
    check(it!=m.nodes.end());
    auto pin=*it;
    auto& part=m.parts[pin.part];
    m.nodes.assign(4096,pin);
    for(int i=0;i<4096;++i) {
        auto& n=m.nodes[i];
        for(int k=0;k<2;++k) {
            double d=(k?i/64:i%64)*16.;
            n.matrix[k][3]+=d;
            n.low[k]+=d;
            n.high[k]+=d;
        }
    }
    m.triangles=int(4096*part.mesh.triangles.size());
    Section s;
    auto normalize=[](Vec p){return Vector3{float(p[0]/1024),float(p[1]/1024),float(p[2]/1024)};};
    auto verify=[&](Plane plane,int limit,bool cached){
        s.begin(m,plane);
        check(s.stable==cached);
        int edges=0;
        for(int id=0;id<limit;++id) {
            auto& n=m.nodes[id];
            if(!n.visible || plane.removed(n)) continue;
            size_t i=0;
            auto next=[&](){
                while(i<part.mesh.triangles.size()) {
                    auto p=clip(triangle(n,part,i++),plane);
                    if(p.count>=3) return p;
                }
                return Polygon{};
            };
            s.render(id,n,part,plane,normalize,[&](const Section::Face& face){
                auto p=next();
                check(p.count==face.count && p.edge==face.edge);
                edges+=p.edge>=0;
                for(int j=0;j<p.count;++j) {
                    auto a=normalize(p.p[j]),b=face.p[j];
                    check(a.x==b.x && a.y==b.y && a.z==b.z);
                }
            });
            check(!next().count);
        }
        return edges;
    };
    Plane z{2,37,false};
    for(int i=0;i<3;++i) check(verify(z,4096,i!=0)==450560);
    check(s.ranges.back().ready);
    m.nodes[0].visible=false;
    verify(z,4,false);
    check(!s.ranges.back().ready);
    m.nodes[0].visible=true;
    verify(z,4,false);
    verify({2,38,false},4,false);
    verify({2,38,true},4,false);
    verify({0,38,true},4,false);
    verify({2,100,false},4,false);
    verify({},4,false);
    check(!s.data && s.ranges.empty());
    std::cout<<"section geometry and invalidation OK\n";
}
