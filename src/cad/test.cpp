#include "model.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <chrono>
#define CHECK(test) do {if (!(test)) throw std::runtime_error(#test);} while(0)
bool near(double x,double y) {return std::abs(x-y)<1e-5;}
double volume(const static3d::Data& mesh) {
    double result=0;
    for (auto t:mesh.triangles) {
        auto a=mesh.vertices.at(t[0]).p,b=mesh.vertices.at(t[1]).p,c=mesh.vertices.at(t[2]).p;
        double v=a[0]*(b[1]*c[2]-b[2]*c[1])+a[1]*(b[2]*c[0]-b[0]*c[2])+a[2]*(b[0]*c[1]-b[1]*c[0]);
        result+=v/6;
        if (mesh.faces==6) {
            // The centre must lie behind every outward-facing box triangle.
            static3d::Vec center{30.4,22.7,21.35};
            for (int i=0;i<3;++i) {b[i]-=a[i]; c[i]-=a[i]; a[i]-=center[i];}
            CHECK(a[0]*(b[1]*c[2]-b[2]*c[1])+a[1]*(b[2]*c[0]-b[0]*c[2])+a[2]*(b[0]*c[1]-b[1]*c[0])>0);
        }
    }
    return result;
}
int main(int argc,char** argv) {
    CHECK(argc==2);
    for (auto name:{"fixture.step","inch.igs","inch.stp"}) {
        auto m=cad::load(std::string(argv[1])+"/"+name);
        bool pair=std::string(name)=="fixture.step";
        CHECK(m.roots==m.transferred && m.roots>0 && m.triangles>0);
        CHECK(m.solids==(pair?2:1) && m.shells==m.solids && m.faces==(pair?9:6));
        CHECK(pair?m.sourceUnit=="millimetre":m.sourceUnit=="INCH");
        CHECK(near(m.low[0],5) && near(m.low[1],10) && near(m.low[2],15));
        CHECK(near(m.high[0],55.8) && near(m.high[1],35.4) && near(m.high[2],pair?47.7:27.7));
        double sum=0;
        for (auto& n:m.nodes) if (n.part>=0) {
            auto& part=m.parts.at(n.part);
            CHECK(n.rgb<0 && std::all_of(part.faceRGB.begin(),part.faceRGB.end(),[](int c){return c<0;}));
            sum+=volume(part.mesh);
        }
        double expected=50.8*25.4*12.7+(pair?720*std::acos(-1.):0);
        CHECK(std::abs(sum/expected-1)<.001);
        std::cout<<name<<" "<<m.triangles<<" triangles\n";
    }
    auto rack=cad::load(std::string(argv[1])+"/rack.step");
    CHECK(rack.nodes.size()==7 && rack.parts.size()==1 && rack.instances==4);
    CHECK(rack.triangles==48 && rack.parts[0].mesh.triangles.size()==12);
    CHECK(rack.nodes[0].label=="Rack" && rack.nodes[1].label=="Lower" && rack.nodes[4].label=="Upper");
    CHECK(rack.nodes[1].definition=="Pair" && rack.nodes[1].end==4);
    CHECK(rack.nodes[3].label=="Right" && rack.nodes[3].definition=="Rail");
    CHECK(rack.nodes[3].depth==2 && rack.nodes[3].part==rack.nodes[6].part);
    auto world=rack.nodes[6].world({30,12,8});
    CHECK(near(world[0],41) && near(world[1],33) && near(world[2],28));
    for (auto& n:rack.nodes) if (n.part>=0) {
        CHECK(n.rgb==0x1f8cf2);
        cad::Vec low{1e9,1e9,1e9},high{-1e9,-1e9,-1e9};
        for (auto& v:rack.parts[n.part].mesh.vertices) {
            auto q=n.world(v.p);
            for (int j=0;j<3;++j) {low[j]=std::min(low[j],q[j]);high[j]=std::max(high[j],q[j]);}
        }
        for (int j=0;j<3;++j) CHECK(near(low[j],n.low[j]) && near(high[j],n.high[j]));
    }
    auto red=[](int c){return c==0xff4019 || c==0xff401a;};
    auto& colors=rack.parts[0].faceRGB;
    CHECK(std::count_if(colors.begin(),colors.end(),red)==2);
    CHECK(std::count(colors.begin(),colors.end(),-1)==10);
    rack.show(1,false);
    CHECK(!rack.nodes[2].visible && !rack.nodes[3].visible && rack.nodes[6].visible);
    rack.show(0,false);
    rack.show(6,true);
    CHECK(rack.nodes[0].visible && rack.nodes[4].visible && !rack.nodes[5].visible);
    auto iges=cad::load(std::string(argv[1])+"/rack.iges");
    CHECK(iges.faces==24 && iges.nodes[0].label=="Rack");
    int overrides=0;
    for (auto& part:iges.parts) overrides+=std::count_if(part.faceRGB.begin(),part.faceRGB.end(),red);
    CHECK(overrides==8);
    bool missing=false;
    try {cad::load(std::string(argv[1])+"/not-present.step");} catch(const cad::Error& e){missing=e.reason==cad::Problem::Read;}
    CHECK(missing);
    CHECK(cad::accepts(".iges") && !cad::accepts(".obj"));
    namespace fs=std::filesystem;
    auto work=fs::temp_directory_path()/("facet-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(work));
    for (auto name:{"broken.step","broken.iges","oversized.stp"}) {
        auto path=work/name;
        std::ofstream(path)<<"invalid data\n";
        bool large=path.extension()==".stp";
        if (large) fs::resize_file(path,64*1024*1024+1);
        bool rejected=false;
        try {cad::load(path.u8string());}
        catch (const cad::Error& e) {rejected=!large || e.reason==cad::Problem::Limit;}
        fs::remove(path);
        CHECK(rejected);
    }
    fs::remove(work);
}
