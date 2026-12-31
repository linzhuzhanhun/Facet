#include "../measure.h"
#include <iostream>
int main(int argc,char** argv) {
    for(int i=1;i<argc;i++) {
        auto s=loadFbx(argv[i]);Bounds b(s);
        auto sub=[](Point a,Point t){return Point{a.x-t.x,a.y-t.y,a.z-t.z};};
        int outward=0;
        for(size_t j=0;j<s.corners.size();j+=3) {
            auto a=s.corners[j],u=sub(s.corners[j+1],a),v=sub(s.corners[j+2],a),r=sub(a,b.center());
            if((u.y*v.z-u.z*v.y)*r.x+(u.z*v.x-u.x*v.z)*r.y+(u.x*v.y-u.y*v.x)*r.z>0) outward++;
        }
        if(s.instances==2) {
            for(size_t j=0;j<s.surfaces.size();) {
                auto end=j+1;while(end<s.surfaces.size() && s.surfaces[end].faceId==s.surfaces[j].faceId) ++end;
                size_t half=(end-j)*3/2;
                for(size_t k=0;k<half;k++) {
                    auto left=3*j+k,right=3*j+half+k-k%3+(3-k%3)%3;
                    auto a=s.attributes.at(left),b=s.attributes.at(right);
                    if(a.u!=b.u || a.v!=b.v || a.color.r!=b.color.r || a.color.g!=b.color.g || a.color.b!=b.color.b || a.color.a!=b.color.a ||
                       s.corners[left].x!=-s.corners[right].x) return 2;
                }
                j=end;
            }
        }
        auto m=s.surfaces[0];
        std::cout<<argv[i]<<' '<<s.up<<' '<<s.metersPerUnit.value_or(0)<<' '<<b.hi.x-b.lo.x<<' '<<b.height()<<' '<<b.hi.z-b.lo.z
        <<' '<<s.vertices<<' '<<s.faces<<' '<<s.triangles<<' '<<outward<<' '<<s.uvFaces.size()<<' '<<s.materials<<' '<<m.texture
        <<' '<<m.base.r<<' '<<m.base.g<<' '<<m.base.b<<' '<<s.bones<<' '<<s.skins<<' '<<s.weights<<' '<<s.clips<<' '<<s.keys<<' '
        <<(s.actions.empty()?0:s.actions[0].seconds)<<std::endl;
    }
}
