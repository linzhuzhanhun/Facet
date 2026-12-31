#include "data.h"
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace static3d;
int main(int argc,char** argv) {
    if(argc!=2)return 1;
    auto load=[&](const char* file) {
        std::ifstream in(std::filesystem::u8path(argv[1])/file,std::ios::binary);
        if(!in)throw std::runtime_error(file);
        return threeMF(in);
    };
    auto a=load("official.3mf");
    if(a.faces!=4 || a.low!=Vec{2,3,4} || a.high!=Vec{12,23,34})return 2;
    auto b=load("assembly.3mf");
    if(b.faces!=8 || b.low!=Vec{-170,20,30} || b.high!=Vec{50,320,330})return 3;
    for(auto file:{"cycle.3mf","path.3mf","external.3mf","script.3mf","doctype.3mf",
                   "index.3mf","unit.3mf","extension.3mf","short.3mf","large.3mf"}) {
        try{load(file);}catch(const Error&){continue;}
        std::cerr<<"unexpected success "<<file<<std::endl;return 4;
    }
    std::cout<<"official and nested dimensions, rejection checks passed\n";
}
