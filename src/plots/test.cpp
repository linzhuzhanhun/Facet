#include "read.h"
#include <sstream>
#include <fstream>
#include <iostream>
#define check(x) verify((x),__LINE__)
void verify(bool x,int line){if(!x)throw std::runtime_error("fixture mismatch at "+std::to_string(line));}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    auto load=[&](std::string name,bool drill=false){
        std::ifstream in(std::string(argv[1])+"/"+name,std::ios::binary);
        try{return plots::read(in,drill);}catch(const dxf::Failure& e){std::cerr<<name<<" line "<<e.line<<"\n";throw;}
    };
    auto edge=load("board-Edge_Cuts.gbr");
    auto b=edge.bounds();
    check(edge.segments==4&&b.low.x==10&&b.high.x==70&&b.low.y==-50&&b.high.y==-10);
    auto cut=load("round-Edge_Cuts.gbr");
    auto& g=cut.groups[0];
    check(cut.segments>200&&std::count_if(g.snaps.begin(),g.snaps.end(),[](auto p){return dxf::distance(p,{35,-20})<1e-8;})==2);
    check(std::any_of(g.lines.begin(),g.lines.end(),[](auto l){return std::abs(l.b.y+23)<.002;}));
    auto inches=load("inch/board.drl",true);
    check(dxf::distance(inches.groups[0].snaps.front(),{40,-30})<.002);
    auto front=load("board-F_Cu.gbr"),back=load("board-B_Cu.gbr");
    check(front.layers.size()==3&&front.groups[0].box.low.x==19&&front.groups[0].box.high.y==-18);
    check(front.groups[2].lines[0].width==.6&&back.groups[1].lines[0].b.x==60);
    for(auto dir:{"","keep/","suppressleading/","suppresstrailing/"}){
        auto d=load(std::string(dir)+"board.drl",true);
        check(d.bounds().low.x==39.5&&d.bounds().high.y==-29.5&&d.segments==64);
    }
    std::string head="%FSLAX24Y24*%%MOMM*%%ADD10C,0.2*%D10*X0Y0D02*";
    auto sample=[](std::string s,bool drill=false){std::istringstream in(s);return plots::read(in,drill);};
    auto arc=sample(head+"G75*G03X200000Y0I100000J0D01*M02*");
    check(std::abs(arc.bounds().low.y+10)<.002&&arc.bounds().high.y==0);
    auto inch=sample("%FSTAX24Y24*%%MOIN*%%ADD10C,0.1*%D10*X01Y02D03*M02*");
    check(inch.groups[0].snaps[0].x==25.4);
    for(auto tail:{"G36*","%LPC*%","G74*","X20Y3D01*","X9999999D03*M02*","D19*M02*","G75*G02X5I0J0D01*M02*","%AMX*%","%TF.FilePolarity,Negative*%"}){
        try{sample(head+"X1Y1D03*"+tail);return 3;}catch(const dxf::Failure&){}
    }
    for(auto s:{"X40Y30","G91","X1.0Y1.0G85X3.0Y2.0","T3","XNaNY1.0"}){
        try{sample(std::string("M48\nMETRIC\nT1C1\n%\nG90\nT1\nX1.0Y1.0\n")+s+"\nM30",true);return 4;}
        catch(const dxf::Failure&){}
    }
    try{sample("M48\n; FORMAT={3:3/ absolute / metric / suppress leading zeros}\nINCH,TZ\nT1C1\n%\nG90\nT1\nX12Y23\nM30",true);return 5;}
    catch(const dxf::Failure&){}
    std::cout<<"KiCad layers, drill formats, arcs, inch and rejection checks passed\n";
}
