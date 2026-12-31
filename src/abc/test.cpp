// Run in the test build directory. Only this test links the writer API.
#include "model.h"
#include <Alembic/AbcGeom/All.h>
#include <Alembic/AbcCoreOgawa/All.h>
#include <filesystem>
#include <fstream>
#include <iostream>
namespace G=Alembic::AbcGeom;
enum Case {Still,Motion,BadIndex,BadUV,Topology,Later};
void writeExample(const char* name,Case mode) {
    G::OArchive file(Alembic::AbcCoreOgawa::WriteArchive(),name);
    auto clock=file.addTimeSampling(G::TimeSampling(.5,2.));
    G::OXform root(file.getTop(),"Stage");
    G::XformSample scale;
    scale.setScale({2,1,1});
    root.getSchema().set(scale);
    G::OXform xf(root,"Panel",clock);
    G::OPolyMesh mesh(xf,"Shape",clock);
    int indices[]={0,1,2,3},counts[]={4};
    if(mode==BadIndex) indices[2]=9;
    G::V2f uv[]={{0,0},{1,0},{1,1},{0,1}};
    unsigned mapping[]={3,2,1,0};
    if(mode==BadUV) mapping[0]=5;
    G::V3f normals[]={{1,0,1}};
    for(int i=0;i<((mode==Still||mode==BadIndex||mode==BadUV)?1:4);++i) {
        G::XformSample x;
        x.setTranslation({1.+i*.25,0.,0.});
        xf.getSchema().set(x);
        G::V3f p[]={{0,0,0},{1,0,0},{1,1+i*.25f,0},{0,1,0}};
        if(i && mode==Later) p[2]=p[1];
        if(i && mode==Topology) std::swap(indices[1],indices[3]);
        G::OPolyMeshSchema::Sample sample({p,4},{indices,4},{counts,1},
            {{uv,4},{mapping,4},G::kFacevaryingScope},{{normals,1},G::kConstantScope});
        mesh.getSchema().set(sample);
    }
}
void require(bool b) {if(!b) throw std::runtime_error("ABC test failed");}
void sparse() {
    G::OArchive file(Alembic::AbcCoreOgawa::WriteArchive(),"sparse.abc");
    G::OXform root(file.getTop(),"Offset");
    G::XformSample parent;
    parent.setTranslation({100,0,0});
    root.getSchema().set(parent);
    G::OXform child(root,"WorldSpace");
    G::XformSample local;
    local.setInheritsXforms(false);
    local.setTranslation({-2,0,0});
    child.getSchema().set(local);
    G::OPolyMesh shown(child,"Plain"),hidden(root,"Hidden");
    G::V3f p[]={{0,0,0},{1,0,0},{0,1,0}};
    int indices[]={0,1,2},counts[]={3};
    G::OPolyMeshSchema::Sample sample({p,3},{indices,3},{counts,1});
    shown.getSchema().set(sample);
    hidden.getSchema().set(sample);
    G::CreateVisibilityProperty(hidden,uint32_t(0)).set(G::kVisibilityHidden);
}
void effects() {
    G::OArchive file(Alembic::AbcCoreOgawa::WriteArchive(),"effects.abc");
    auto slow=file.addTimeSampling(G::TimeSampling(.5,1.));
    auto fast=file.addTimeSampling(G::TimeSampling(.25,1.));
    G::OXform parent(file.getTop(),"FX");
    G::XformSample x;
    x.setTranslation({1,0,0});
    parent.getSchema().set(x);
    G::OPolyMesh mesh(parent,"Sheet",slow);
    G::OPoints dots(parent,"Particles",fast);
    G::OCurves hair(parent,"Trails",slow);
    G::V3f p[]={{0,0,0},{1,0,0},{1,1,0},{0,1,0}};
    int idx[]={0,1,2,0,2,3},faces[]={3,3};
    G::V2f uv[]={{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}};
    G::V3f normals[]={{0,0,1},{0,0,-1}};
    G::V3f path[]={{-1,0,0},{-.5f,1,0},{-1,1,0},{1,-.5f,0},{0,-.5f,0}};
    int counts[]={3,2};
    for(int n:{1,2,0,1}) {
        size_t nf=n;
        mesh.getSchema().set({{p,nf?nf+2:0},{idx,3*nf},{faces,nf},
            {{uv,3*nf},G::kFacevaryingScope},{{normals,nf},G::kUniformScope}});
        hair.getSchema().set({{path,nf?2*nf+1:0},{counts,nf},G::kLinear,
                              n==2?G::kPeriodic:G::kNonPeriodic});
    }
    G::V3f pts[]={{1.25f,0,0},{1.5f,.5f,0},{1.75f,1,0}};
    uint64_t ids[]={10,20,30};
    for(size_t n:{1,3,2,1,0,0,3})
        dots.getSchema().set(G::OPointsSchema::Sample({pts,n},G::UInt64ArraySample(ids,n)));
}
void curveCase(bool cubic) {
    G::OArchive file(Alembic::AbcCoreOgawa::WriteArchive(),cubic?"cubic.abc":"miscount.abc");
    G::OCurves c(file.getTop(),"Strand");
    G::V3f path[]={{0,0,0},{0,1,0},{1,1,0},{1,0,0}};
    int count=cubic?4:5;
    c.getSchema().set({{path,4},{&count,1},cubic?G::kCubic:G::kLinear});
}
void verifyEffects() {
    effects();
    abc::Archive a("effects.abc");
    require(a.times==std::vector<double>({1,1.25,1.5,1.75,2,2.25,2.5}));
    auto second=a.sample(2);
    require(second.mesh.faces==2 && second.corners.size()==6 && second.mesh.triangles[1][2]==5);
    require(second.corners[5].normal[2]==-1 && second.corners[5].uv[1]==1);
    require(second.points.size()==2 && second.strands.size()==2 && second.strands[0].closed);
    require(second.strands[1].first==3 && second.controls.size()==5);
    require(second.bounds.low[0]==0 && second.bounds.high[0]==2.5 && second.bounds.low[1]==-.5);
    require(a.sample(4).bounds.empty && a.sample(5).strands.empty());
    auto first=a.sample(0);
    require(first.corners.size()==3 && first.points.size()==1 && !first.strands[0].closed);
    require(a.sample(1).mesh.faces==1 && a.sample(1).points.size()==3);
    require(a.sample(6).bounds.high[0]==2.75);
    for(bool cubic:{true,false}) {
        curveCase(cubic);
        try {abc::Archive(cubic?"cubic.abc":"miscount.abc").sample(0); require(false);}
        catch(const abc::Error& e) {require(e.reason==(cubic?abc::Problem::Curve:abc::Problem::Index));}
    }
    std::ofstream("large.abc",std::ios::binary).seekp(256ull<<20).put(0);
    try {abc::Archive large("large.abc"); require(false);}
    catch(const abc::Error& e) {require(e.reason==abc::Problem::Limit);}
    std::filesystem::remove("large.abc");
    std::cout<<"effects OK"<<std::endl;
}
int main(int argc,char**) {
    writeExample("panel.abc",Still);
    abc::Archive a("panel.abc");
    auto f=a.sample(0);
    require(a.paths.back()=="/Stage/Panel/Shape" && a.times.size()==1);
    require(f.mesh.low[0]==2 && f.mesh.high[0]==4 && f.mesh.triangles.size()==2);
    require(f.uvs==1 && f.normals==1 && f.corners[0].uv[1]==1);
    require(std::abs(f.corners[0].normal[0]-1/std::sqrt(5.))<1e-6);
    std::cout<<"static OK"<<std::endl;
    if(argc>1) return 0;
    sparse();
    auto plain=abc::Archive("sparse.abc").sample(0);
    require(plain.meshes==1 && plain.mesh.low[0]==-2 && !plain.normals && !plain.uvs);
    writeExample("motion.abc",Motion);
    abc::Archive m("motion.abc");
    require(m.times==std::vector<double>({2,2.5,3,3.5}));
    for(int i:{0,3,2,1,0}) {
        auto frame=m.sample(i);
        require(frame.mesh.low[0]==2+i*.5 && frame.mesh.high[1]==1+i*.25);
    }
    auto reject=[](Case mode,abc::Problem reason) {
        writeExample("bad.abc",mode);
        try {
            abc::Archive b("bad.abc");
            b.sample(0);
            if(mode==Later) b.sample(1);
        } catch(const abc::Error& e) {require(e.reason==reason);return;}
        require(false);
    };
    reject(BadIndex,abc::Problem::Index);
    reject(BadUV,abc::Problem::Attribute);
    writeExample("topology.abc",Topology);
    abc::Archive t("topology.abc");
    require(t.sample(0).mesh.vertices[1].p[0]==4 && t.sample(1).mesh.vertices[1].p[0]==2.5);
    verifyEffects();
    reject(Later,abc::Problem::Polygon);
    std::ofstream("short.abc")<<"Ogawa";
    try {abc::Archive broken("short.abc");require(false);} catch(const abc::Error&) {}
    std::cout<<"motion and rejection OK\n";
}
