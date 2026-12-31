#include "data.h"
#include <fstream>
#include <iostream>
#include <string>
using namespace static3d;
int main(int argc,char** argv){
    if(argc!=2)return 2;
    auto load=[&](std::string name){
        std::ifstream in(std::string(argv[1])+"/"+name+".amf",std::ios::binary);
        if(!in)throw std::runtime_error(name);
        return amf(in);
    };
    auto check=[](bool pass){if(!pass)throw std::runtime_error("AMF mismatch");};
    for(auto name:{"c","packed","stored","default"}){
        auto d=load(name);
        check(d.faces==12 && d.triangles.size()==12 && d.vertices.size()==8);
        check(d.low==Vec{2,3,4} && d.high==Vec{12,23,34});
    }
    auto d=load("instances");
    check(d.faces==24 && d.vertices.size()==16 && d.low==Vec{-18,3,4} && d.high==Vec{42,23,34});
    for(int i=12;i<24;i++)for(auto k:d.triangles[i])check(k>=8 && k<16);
    check(std::abs(load("inch").high[2]-863.6)<1e-8);
    check(load("meter").low[0]==2000);
    for(auto name:{"bad","index","doctype","nan","path","unit","script","nested","rotate",
                   "material","short","crc","multi","missing","limit","flat","curve"}){
        try{load(name);}catch(const Error&){continue;}
        throw std::runtime_error(name);
    }
    std::cout<<"AMF bounds, instances, units, ZIP and rejection checks passed\n";
}
