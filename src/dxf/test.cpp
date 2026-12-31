#include "camera.h"
#include <fstream>
#include <sstream>
using namespace dxf;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(0)
Drawing read(std::string s) {
    std::istringstream in(s);
    return parse(in);
}
void reject(std::string s) {
    try {read(s);} catch (const Failure&) {return;}
    throw std::runtime_error("invalid DXF accepted");
}
bool near(double a,double b){return std::abs(a-b)<1e-8;}
int main() {
    std::ifstream in("plate.dxf");
    auto d=parse(in);
    CHECK(d.units==4 && d.instances==4 && d.placeholders==1 && d.skipped==1 && d.warnings[0].find("TEXT")!=std::string::npos);
    auto b=d.bounds();
    CHECK(near(b.high.x,130) && near(b.low.x,0) && near(b.high.y,60));
    CHECK(d.layers.back().name=="Guides" && !d.layers.back().visible);
    d.layers.back().visible=true;
    CHECK(d.bounds().low.x==-10 && d.bounds().high.x==140);
    d.layers.back().visible=false;
    bool orange=false,yellow=false;
    for (auto& g:d.groups) for (auto& l:g.lines) {
        orange|=l.rgb==0xff8833;
        yellow|=l.rgb==0xffff00;
    }
    CHECK(orange && yellow);
    dxf::Camera cam;
    cam.fit(d);
    bool found=false;
    auto p=cam.snap(d,cam.screen({15,15}),found);
    CHECK(found && near(p.x,15) && near(p.y,15));
    for (auto& l:d.layers) if (l.name=="Holes") l.visible=false;
    cam.snap(d,cam.screen({15,15}),found);
    CHECK(!found);
    auto cursor=cam.screen({100,60});
    cam.zoom(cursor,3);
    CHECK(distance(cam.world(cursor),{100,60})<1e-8);
    cam.pan({43,-28});
    CHECK(distance(cam.world(cursor+Point{43,-28}),{100,60})<1e-8);
    std::string pre="0\nSECTION\n2\nENTITIES\n",post="0\nENDSEC\n0\nEOF\n";
    std::string line="0\nLINE\n10\n0\n20\n0\n11\n3\n21\n4\n";
    auto inches=read("0\nSECTION\n2\nHEADER\n9\n$INSUNITS\n70\n1\n0\nENDSEC\n"+pre+line+
        "0\nELLIPSE\n0\nLINE\n67\n1\n0\nLINE\n210\n1\n"+post);
    CHECK(inches.units==1 && inches.paper==1 && inches.skipped==2 && distance({},inches.bounds().high)==5);
    auto arc=read(pre+"0\nARC\n10\n0\n20\n0\n40\n10\n50\n315\n51\n45\n"+post);
    CHECK(near(arc.bounds().high.x,10) && near(arc.bounds().low.y,-std::sqrt(50.)));
    std::string lw="0\nLWPOLYLINE\n90\n2\n10\n0\n20\n0\n42\n-1\n10\n10\n20\n0\n";
    CHECK(near(read(pre+lw+post).bounds().high.y,5));
    std::string pair="0\nLWPOLYLINE\n90\n2\n70\n1\n10\n0\n20\n0\n";
    std::string other="10\n20\n20\n0\n",bulge="42\n1\n";
    auto lower=read(pre+pair+bulge+other+post);
    auto upper=read(pre+pair+other+bulge+post);
    CHECK(near(lower.bounds().low.y,-10) && near(lower.bounds().high.y,0));
    CHECK(near(upper.bounds().high.y,10) && near(upper.bounds().low.y,0));
    CHECK(near(distance(lower.groups[0].lines.back().a,lower.groups[0].lines.back().b),20));
    CHECK(near(distance(upper.groups[0].lines.front().a,upper.groups[0].lines.front().b),20));
    CHECK(std::string(unit(lower.units))=="?" && std::string(unit(inches.units))=="in");
    auto old=read(pre+"0\nPOLYLINE\n70\n1\n0\nVERTEX\n10\n0\n20\n0\n0\nVERTEX\n10\n10\n20\n0\n42\n1\n0\nSEQEND\n"+post);
    CHECK(near(old.bounds().high.y,5));
    std::string blocks="0\nSECTION\n2\nBLOCKS\n0\nBLOCK\n2\nB\n10\n1\n20\n0\n";
    std::string endBlock="0\nENDBLK\n0\nENDSEC\n";
    std::string insert="0\nINSERT\n2\nB\n10\n10\n20\n5\n41\n2\n42\n3\n50\n90\n";
    auto ellipse=read(blocks+"0\nCIRCLE\n10\n1\n20\n0\n40\n2\n"+endBlock+pre+insert+post);
    CHECK(near(ellipse.bounds().low.x,4) && near(ellipse.bounds().high.x,16));
    CHECK(near(ellipse.bounds().low.y,1) && near(ellipse.bounds().high.y,9));
    auto t=read(blocks+line+endBlock+pre+insert+post);
    CHECK(near(t.bounds().low.x,-2) && near(t.bounds().high.x,10) && near(t.bounds().low.y,3) && near(t.bounds().high.y,9));
    auto full=read(pre+"0\nARC\n10\n0\n20\n0\n40\n5\n50\n0\n51\n360\n"+post);
    CHECK(near(full.bounds().low.x,-5) && near(full.bounds().high.y,5));
    auto nested=read(blocks+line+ "0\nENDBLK\n0\nBLOCK\n2\nN\n10\n0\n20\n0\n"+insert+endBlock+pre+
        "0\nINSERT\n2\nN\n8\nParent\n10\n10\n20\n-5\n"+post);
    CHECK(nested.instances==2 && near(nested.bounds().low.x,8) && near(nested.bounds().high.y,4));
    nested.layers[0].visible=false;
    CHECK(nested.bounds().empty);
    reject(blocks+insert+endBlock+pre+insert+post);
    reject(pre+line);
    reject("AutoCAD Binary DXF\r\n");
    reject(pre+"0\nLINE\n10\nnan\n"+post);
    reject(pre+"0\nPOLYLINE\n"+post);
    reject(pre+lw+"10\n1\n20\n2\n"+post);
    reject(pre+"0\nCIRCLE\n10\n0\n20\n0\n40\n-1\n"+post);
    reject(pre+line+"0\nLINE\n10\n0\n"+post);
    reject(pre+line+std::string(9000,'1')+post);
}
