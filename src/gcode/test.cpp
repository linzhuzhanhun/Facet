#include "path.h"
#include <fstream>
#include <sstream>
#include <cmath>
#include <stdexcept>
#define CHECK(x) if (!(x)) throw std::runtime_error(#x)
int main(int argc,char** argv) {
    CHECK(argc==2);
    std::ifstream file(argv[1],std::ios::binary);
    auto a=gcode::parse(file);
    CHECK(a.moves.size()==12 && a.deposits==8 && a.layers.size()==2);
    CHECK(std::abs(a.layers[1].z-a.layers[0].z-.2)<1e-8 && a.high.z==1 && a.high.y==50);
    CHECK(a.unsupported==1 && a.malformed==0);
    // Windows text mode would interpret SUB in the comment as end of file.
    std::istringstream windows("\xef\xbb\xbfG91\r\nG1 X5 E1 ;\x1a\r\nG1 X2 E2\r\n");
    auto relative=gcode::parse(windows);
    CHECK(relative.moves.size()==2 && relative.high.x==7);
    std::istringstream input("g91\ng1x-2e1\nG90\nG92 X0 E0\nG1 X3 E1\nG1 X99 Ynan E10\nG2 X23 K4\nG1 X4 E0\nG1 X4 X9\nG1 X5 E.2");
    auto b=gcode::parse(input);
    CHECK(b.moves.size()==4 && b.low.x==-2 && b.high.x==3 && b.deposits==3);
    CHECK(b.issues.at(0).line==6 && b.malformed==2 && b.unsupported==1);
    for (std::string s:{"; empty","G20\nG1 X","G1 Xinf\nG20"}) {
        std::istringstream bad(s);
        try { gcode::parse(bad); } catch (const std::runtime_error&) {continue;}
        return 1;
    }
    gcode::Selection s;
    gcode::Summary stats;
    s.all(a);
    s.travel=false;
    stats.update(a,s);
    CHECK(stats.low.x==10 && stats.high.z==.44 && stats.extrusions==8 && !stats.travels);
    s.step(a,-1,false);
    stats.update(a,s);
    CHECK(s.last==0 && stats.extrusions==4 && stats.high.z==.24);
    s.step(a,1,true);
    CHECK(s.first==0 && s.last==1);
    s.step(a,1,false);
    s.travel=true;
    s.deposit=false;
    stats.update(a,s);
    CHECK(stats.travels==3 && stats.high.z==1 && !stats.extrusions);
    std::istringstream modes("G21\nG90\nM83\nG1 X1 E2\nG1 X2 E1\nG91\nM82\nG1 X2 E2\nG91\nG1 X1 E1\nG90\nG1 X6 E1");
    auto m=gcode::parse(modes);
    CHECK(m.deposits==3 && m.moves[2].to.x==4 && m.high.x==6);
    std::istringstream arc("G0 X10 Z.2\nG3 X-10 I-10 E1\nG91\nG2 X20 I10 E1\nG2 I-10 E1\nG2 X100 I2 E99\nG18\nG3 I1\nG17\nG1 X2 E1\nG1 X");
    auto c=gcode::parse(arc);
    CHECK(c.issues.size()==4 && c.issues[0].reason==gcode::Reason::Arc);
    CHECK(c.issues[3].line==11 && c.moves.back().to.x==12 && c.layers.size()==1);
    CHECK(c.high.y==10 && c.low.y==-10 && c.moves[1].to.y>0);
    for (auto str: {std::string("G1 X1\n")+std::string(5000,'X'),std::string("G1 X")}) {
        std::istringstream truncated(str);
        try {gcode::parse(truncated);} catch (const std::runtime_error&) {continue;}
        return 1;
    }
    std::istringstream units("G21\nG1 X2\nG20\nG1 X3 E1\nG21\nG91\nM82\nG1 X1 E25.4");
    auto inch=gcode::parse(units);
    CHECK(std::abs(inch.high.x-77.2)<1e-8 && inch.deposits==1);
    std::istringstream helix("G20\nG0 X1\nG3 X0 Y1 R1 Z1 E1\nG21\nG2 I0 J-25.4 Z30 E31");
    auto h=gcode::parse(helix);
    CHECK(h.layers.size()==2 && !h.layers.front().planar && h.issues.empty());
    CHECK(h.moves.back().to.z==30 && h.low.x==-25.4 && h.high.y==25.4);
    CHECK(std::abs(h.moves.at(10).to.z-12.7)<1e-7);
    for (size_t i=1;i<h.moves.size();++i) CHECK(h.moves[i].to.z>h.moves[i-1].to.z);
    std::istringstream radius("G0 X10\nG3 X0 Y10 R-10 E1\nG2 X20 R1\nG2 I1 R2\nG2 R10\nG2 X10 Y0 R10 E2");
    auto r=gcode::parse(radius);
    CHECK(r.issues.size()==3 && r.high.x==20 && r.high.y==20);
    CHECK(r.issues.front().next==55 && r.layerAt(54)==0);
    CHECK(r.moves.back().to.x==10 && r.moves.back().to.y==0);
    std::ostringstream many;
    many<<"M83\n";
    for (int l=1;l<=4;++l) {
        many<<"G0 X0 Z"<<l<<"\n";
        for (int x=1;x<=610;++x) many<<"G1 X"<<x<<" E1\n";
    }
    std::istringstream blocks(many.str());
    auto indexed=gcode::parse(blocks);
    s={1,2,false,true};
    stats.update(indexed,s);
    CHECK(stats.extrusions==1220 && stats.low.x==0 && stats.high.x==610);
    CHECK(stats.low.z==2 && stats.high.z==3 && indexed.layerAt(611)==1);
    s.deposit=false;
    stats.update(indexed,s);
    CHECK(!stats.travels && !stats.extrusions && stats.high.x==0);
    s.travel=true;
    std::istringstream plane("G90.1\nG2 I5\nG91.1\nG3 I5\nG1 X9 X3\nG1 X2");
    auto d=gcode::parse(plane);
    CHECK(d.issues.size()==3 && d.issues.back().reason==gcode::Reason::Duplicate);
    CHECK(d.layers.empty() && d.high.x==10 && d.moves.back().to.x==2);
    s.all(d);
    s.step(d,1,true);
    stats.update(d,s);
    CHECK(stats.travels==int(d.moves.size()));
}
