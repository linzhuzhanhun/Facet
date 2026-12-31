#include "board.h"
#include <fstream>
#include <sstream>
#include <iostream>
int main(int argc,char** argv){
    if(argc!=3)return 2;
    auto test=[](bool ok){if(!ok)throw std::runtime_error("PCB check");};
    std::ifstream in(argv[1]),euro(argv[2]);
    auto d=pcb::parse(in);
    auto b=d.bounds();
    test(d.units==4&&d.layers.size()==3&&b.low.x==10&&b.high.x==70&&b.low.y==-50&&b.high.y==-10);
    test(d.groups[1].lines.size()==101&&d.groups[2].lines.size()==97);
    test(dxf::distance(d.groups[1].snaps[0],{20,-20})<1e-8);
    test(d.groups[1].box.low.x==19&&d.groups[1].box.high.y==-18);
    test(std::count_if(d.groups[1].lines.begin(),d.groups[1].lines.end(),[](auto l){return l.width==.6;})==1);
    d.layers[0].visible=false;d.layers[1].visible=false;
    test(d.bounds().low.x==39&&d.bounds().high.x==60);
    auto euroBoard=pcb::parse(euro);
    auto box=euroBoard.groups[0].box;
    test(box.high.x-box.low.x==160&&box.high.y-box.low.y==100);
    for(std::string s:{"(kicad_pcb","(kicad_pcb (version nan))","(x \"oops)","()"}){
        std::istringstream bad(s);
        try{pcb::parse(bad);return 3;}catch(const dxf::Failure&){}
    }
    std::string head="(kicad_pcb (version 20241229)(layers (0 F.Cu signal)(2 B.Cu signal))";
    std::string segment="(segment (start 0 0)(end 2 1)(width .4)(layer F.Cu))";
    std::istringstream partial(head+segment+"(arc)(zone)(footprint X (at 5 6)(pad 1 thru_hole circle (at 0 0)(size 3 3)(drill 1)(layers *.Cu))))");
    auto mixed=pcb::parse(partial);
    test(mixed.skipped==2&&mixed.groups[1].lines.size()==97&&mixed.groups[2].lines.size()==96);
    for(auto tail:{"(via)","(segment (start nan 0)(end 1 1)(layer F.Cu)(width 1))",
                   "(segment (start 0 0)(end 1 1)(layer F.Cu)(width -1))","(layers)"}){
        std::istringstream bad(head+segment+tail+")");
        try{pcb::parse(bad);return 4;}catch(const dxf::Failure&){}
    }
    std::string nested="x";
    for(int i=0;i<60;i++)nested="(a "+nested+")";
    std::istringstream bad(head+segment+nested+")");
    try{pcb::parse(bad);return 5;}catch(const dxf::Failure&){}
    std::cout<<"PCB geometry, rotation, layer masking and EuroCard passed\n";
}
