#include "sample.h"
#include <iostream>
int main(int argc,char** argv) {
    if(argc==3 && std::string(argv[1])=="--normals"){
        auto s=loadFbx(argv[2]);
        if(motion::inspect(s)!=motion::Issue::None)return 14;
        std::vector<Point> points,normals;
        for(double t:{0.,.5,1.}){
            if(motion::sample(s,0,t,points,nullptr,nullptr,&normals)!=motion::Issue::None ||
               normals.size()!=s.corners.size())return 15;
            for(size_t i=0;i<normals.size();i++){
                double a=s.corners[i].y>0?t*placement::rad*15:0;
                auto n=normals[i];
                if(std::hypot(n.x-cos(a),n.y-sin(a),n.z)>1e-6)return 16;
            }
        }
        std::cout<<"authored split normals followed bone rotation\n";
        return 0;
    }
    if(argc==1) {
        for(size_t n:{1,20000,20001,600000,900000})
            if(1+(n-1)/cornerlines::stride(n)>cornerlines::limit)return 17;
        auto matrix=ufbx_identity_matrix;
        matrix.m00=-2;matrix.m11=3;
        auto n=cornerlines::normal(matrix,{1,1,0});
        if(std::hypot(n.x+3/sqrt(13.),n.y-2/sqrt(13.))>1e-6)return 18;
        placement::Pose p;p.degrees[2]=90;p.scale={2,3,1};
        n=cornerlines::Direction(p)({1,1,0});
        if(std::hypot(n.x+2/sqrt(13.),n.y-3/sqrt(13.))>1e-6)return 19;
        auto s=loadFbx("samples/rig.fbx");
        if(motion::inspect(s)!=motion::Issue::None || s.skins!=1 || s.clips!=1) return 6;
        std::vector<Point> v;
        cornerlines::collect(s,nullptr,v);
        for(auto n:v)if(n.x||n.y||n.z)return 20;
        auto rig=motion::skeleton(s);
        if(rig.list.size()!=2 || rig.list[0].parent!=-1 || rig.list[1].parent!=0)return 11;
        for(double f:{0.,.5,1.}) {
            if(motion::sample(s,0,f,v)!=motion::Issue::None) return 7;
            double angle=f*3.141592653589793/12.;
            for(size_t i=0;i<v.size();i++) {
                auto p=s.corners[i];
                double x=p.x,y=p.y;
                if(y>0) {
                    x=p.x*std::cos(angle)-p.y*std::sin(angle);
                    y=100+p.x*std::sin(angle)+p.y*std::cos(angle);
                }
                if(std::abs(v[i].x-x)>1e-5 || std::abs(v[i].y-y)>1e-5 || std::abs(v[i].z-p.z)>1e-5) {
                    std::cerr<<f<<" expected "<<x<<","<<y<<" got "<<v[i].x<<","<<v[i].y<<std::endl;
                    return 8;
                }
            }
        }
        s.bindings[0].corner=UINT32_MAX;
        if(motion::sample(s,0,.5,v)!=motion::Issue::Invalid) return 9;
        s.bindings.clear();
        if(motion::inspect(s)!=motion::Issue::Limit) return 10;
        std::cout<<"rig rotation, invalid index and limit passed\n";
        return 0;
    }
    if(argc!=2) return 1;
    auto s=loadFbx(argv[1]);
    auto r=motion::range(s,0);
    std::cout<<s.skins<<" skins "<<s.clips<<" clips "<<r.start<<".."<<r.end<<" fps "<<r.fps<<" issue "<<int(motion::inspect(s))<<std::endl;
    if(motion::inspect(s)!=motion::Issue::None || s.weights!=16 || s.clips!=1 ||
       std::abs(r.start-1./24)>1e-7 || std::abs(r.end-r.start-1)>1e-7) return 2;
    std::vector<Point> v;
    auto rig=motion::skeleton(s);
    if(rig.list.size()!=2 || rig.list[0].parent!=-1 || rig.list[1].parent!=-1 ||
        rig.list[1].name!="Slide" || std::abs(rig.list[1].rest.x-200)>.001)return 12;
    std::vector<Point> origins,rest,normals;
    cornerlines::collect(s,nullptr,rest);
    if(rest.size()!=s.corners.size())return 21;
    for(double fraction:{0.,.5,1.}) {
        auto error=motion::sample(s,0,r.start+(r.end-r.start)*fraction,v,&rig,&origins,&normals);
        if(error!=motion::Issue::None) return 3;
        if(normals.size()!=rest.size())return 22;
        for(size_t j=0;j<rest.size();++j){
            auto a=rest[j],b=normals[j];
            if(std::abs(std::hypot(a.x,a.y,a.z)-1)>1e-5 ||
               std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)>1e-5)return 23;
        }
        if(origins.size()!=2 || std::abs(origins[1].x-200-200*fraction)>.001)return 13;
        std::cout<<v[0].x<<" vs "<<s.corners[0].x<<std::endl;
        for(size_t i=0;i<v.size();i++) {
            auto p=s.corners[i];
            if(std::abs(v[i].x-p.x-(p.x>0?150:50)*fraction)>.001 ||
               std::abs(v[i].y-p.y)>.001 || std::abs(v[i].z-p.z)>.001) return 4;
        }
    }
    if(motion::sample(s,0,r.end+1,v)!=motion::Issue::Time || motion::sample(s,1,0,v)!=motion::Issue::Time) return 5;
    std::cout<<"weighted corners passed\n";
}
