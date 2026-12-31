// Optional Linux parser benchmark for grid.py.
#include "drawing.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <sys/resource.h>

int main(int argc,char** argv) {
    if (argc!=2) return 1;
    std::ifstream in(argv[1]);
    auto t=std::chrono::steady_clock::now();
    auto d=dxf::parse(in);
    auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t);
    rusage u{};
    getrusage(RUSAGE_SELF,&u);
    auto b=d.bounds();
    std::cout<<"parse_ms "<<ms.count()<<" peak_KiB "<<u.ru_maxrss<<" segments "<<d.segments<<"\n";
    return !(d.segments==100000 && !d.skipped && b.low.x==0 && b.low.y==0 && b.high.x==500 && b.high.y==200);
}
