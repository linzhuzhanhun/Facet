// Linux-only optional benchmark. Input from large.py.
#include "path.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <sys/resource.h>
int main(int argc,char** argv) {
    if (argc!=2) return 1;
    std::ifstream file(argv[1]);
    using Clock=std::chrono::steady_clock;
    auto start=Clock::now();
    auto p=gcode::parse(file);
    auto loaded=Clock::now();
    gcode::Selection s;
    gcode::Summary stats;
    s.all(p);
    int sum=0;
    for (int i=0;i<100;++i) {
        s.travel=i%2;
        stats.update(p,s);
        sum+=stats.extrusions+stats.travels;
    }
    auto end=Clock::now();
    rusage usage{};
    getrusage(RUSAGE_SELF,&usage);
    using Ms=std::chrono::duration<double,std::milli>;
    std::cout<<"parse_ms "<<Ms(loaded-start).count()<<" filter100_ms "<<Ms(end-loaded).count()
             <<" peak_KiB "<<usage.ru_maxrss<<" count "<<sum<<"\n";
    return !(p.layers.size()==800 && sum==88040000 && stats.high.z==160 &&
             stats.high.y==200 && stats.high.x==100 && p.issues.empty());
}
