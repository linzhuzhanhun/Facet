#include "model.h"
#include <cmath>
#include <filesystem>
#include <iostream>
namespace fs=std::filesystem;
using namespace gltf;
void check(bool ok) {if(!ok) throw std::runtime_error("glTF check failed");}
int main(int argc,char** argv) {
    if(argc!=2 && argc!=4) return 1;
    auto dir=fs::u8path(argv[1]);
    auto read=[&](const char* file){return load((dir/file).u8string());};
    auto m=read("instances.gltf");
    auto& s=m.scene;
    check(s.instances==2 && s.faces==4 && s.uvSets==2 && s.metersPerUnit==1 && s.up=="+Y");
    check(m.sourceCounts.vertices==4 && m.sourceCounts.edges==5 && m.sourceCounts.triangles==2);
    check(s.vertices==8 && s.edges==10 && s.triangles==4);
    auto a=s.corners[0],b=s.corners[1],c=s.corners[2],p=s.corners[6];
    check(a.x==6 && a.y==2 && a.z==6 && (b.x-a.x)*(c.y-a.y)-(c.x-a.x)*(b.y-a.y)>0);
    check(std::abs(p.x-15)<1e-5 && std::abs(p.y-4)<1e-5 && p.z==6);
    check(m.normals[0].z==1 && s.attributes[0].color.g==1 && !s.attributes[0].color.r);
    check(m.samplers.size()==1 && m.samplers[0].s==33071 && m.samplers[0].t==33648);
    for(auto mode:{Base,Normal,Occlusion,Roughness,Metallic}) {
        m.select(mode);
        check(s.surfaces[0].texture==0);
        check(s.attributes[0].u==((mode==Base || mode==Occlusion)?.25f:.75f));
    }
    for(auto name:{"badjoint.gltf","badweight.gltf","badmode.gltf","outside.gltf","remote.gltf","absolute.gltf","corrupt.gltf","required.gltf",
        "cycle.gltf","offset.gltf","badindex.gltf","missinguv.gltf","short.glb","oversize.gltf",
        "badstride.gltf","sparse.gltf","deep.gltf","badimage.gltf","badnumber.gltf"}) {
        try {read(name);} catch(const Error&) {continue;}
        std::cerr<<"unexpected success "<<name<<std::endl;return 2;
    }
    auto n=read("normals.gltf").normals[0];
    double length=std::hypot(.5,1./3);
    check(std::abs(n.x+.5/length)<1e-6 && std::abs(n.y-(1./3)/length)<1e-6);
    auto tri=read("plain.gltf");
    check(tri.scene.vertices==3 && tri.scene.edges==3 && tri.scene.faces==1 && tri.scene.textures.empty());
    auto rig=read("weighted.gltf");
    Frame frame;
    check(rig.scene.clips==4 && rig.scene.corners.front().x==0);
    auto pose=[&](size_t clip,double t,double x,double y) {
        rig.sample(clip,t,frame);
        auto a=frame.points.front();
        check(std::abs(a.x-x)<1e-5 && std::abs(a.y-y)<1e-5 && frame.normals.front().z==1);
    };
    auto helper=read("helper.gltf");
    helper.sample(0,1,frame);
    check(helper.rig.list.size()==2 && helper.rig.list[1].parent==0 &&
        frame.origins[1].x==4 && frame.origins[1].y==1);
    check(rig.rig.list.size()==2 && rig.rig.list[1].parent==-1);
    pose(0,1,.75,-1);pose(1,1,2,-1);pose(2,1.9,0,-1);pose(2,2,-1,-1);
    bool refused=false;
    try {rig.sample(3,1,frame);} catch(const Error&) {refused=true;}
    check(refused);
    pose(0,2,1.5,-1);
    check(read("identitybind.gltf").scene.corners.front().x==1.5);
    auto rigid=read("rigid.gltf");
    rigid.sample(0,1,frame);
    check(std::abs(frame.points[0].z+2)<1e-5 && std::abs(frame.normals[0].x-1)<1e-5);
    auto cubic=read("cubic.gltf");
    check(cubic.animation && !cubic.scene.clips && cubic.scene.faces==2);
    if(argc==4) {
        auto cube=load((fs::u8path(argv[2])/"weighted.glb").u8string());
        check(cube.scene.clips==1);
        cube.sample(0,cube.scene.actions[0].seconds,frame);
        check(cube.rig.list.size()==2 && cube.rig.list[1].name=="Slide" &&
            std::abs(cube.rig.list[1].rest.x-2)<1e-5 && std::abs(frame.origins[1].x-4)<1e-5);
        for(size_t i=0;i<frame.points.size();i++){
            auto x=cube.scene.corners[i].x;
            check(std::abs(std::abs(x)-1)<1e-5 && std::abs(frame.points[i].x-x-(x>0?1.5:.5))<1e-5);
        }
        dir=fs::u8path(argv[2]);
        auto x=read("cube.gltf"),y=read("cube.glb");
        check(x.scene.instances==1 && x.scene.faces==12 && y.scene.faces==12 && x.scene.materials==2);
        for(auto model:{&x,&y}){
            check(model->sourceCounts.vertices==24 && model->sourceCounts.edges==30 && model->sourceCounts.triangles==12);
            check(model->scene.vertices==24 && model->scene.edges==30);
        }
        check(x.images.size()==1 && x.images==y.images && x.uv==y.uv);
        for(size_t i=0;i<36;i++) {
            auto l=x.scene.corners[i],r=y.scene.corners[i];
            check(l.x==r.x && l.y==r.y && l.z==r.z);
        }
        auto k=load(argv[3]);
        check(k.scene.vertices==24 && k.scene.edges==30 && k.scene.faces==12 && k.images.size()==1 && k.scene.uvSets==1);
    }
    std::cout<<"glTF instance, winding, normals, maps, bounds and refusals passed\n";
}
