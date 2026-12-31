#include "image.h"
#include <cmath>
#include <iostream>
using namespace raster;
#define CHECK(x) do {if(!(x)) throw std::runtime_error(#x);} while(0)
int main() {
    auto p=load("偏移 40.exr",".exr");
    CHECK(p.exr && p.alpha && p.originX==-2 && p.originY==5 && p.bits==96);
    CHECK(p.layout=="R:H G:F B:H A:F (-2,5)");
    CHECK(p.rgb(0,0)[0]==4 && p.rgb(0,0)[1]==-1 && p.rgb(0,0)[3]==.25 && p.rgb(7,7)[2]==8);
    CHECK(std::isnan(p.rgb(1,0)[0]) && std::isinf(p.rgb(2,0)[0]) && p.rgb(3,0)[0]<0);
    auto s=p.stats[0];
    CHECK(s.nan==1 && s.posInf==1 && s.negInf==1 && s.negative==64 && s.low==-1 && s.high==8);
    CHECK(p.stats[4].finite==64 && p.stats[4].low==.25);
    CHECK(!load("rgb.exr",".exr").alpha);
    auto y=load("gray.exr",".exr");
    CHECK(y.components==1 && y.stats[0].finite==64 && y.rgb(1,1)[0]==-1);
    CHECK(!load("nan.exr",".exr").stats[0].finite);
    auto reject=[](const char* file,Issue expected) {
        try {load(file,".exr");} catch(const Failure& e) {CHECK(e.reason==expected);return;}
        throw std::runtime_error(file);
    };
    reject("depth.exr",Issue::ExrChannels);reject("uint.exr",Issue::ExrChannels);
    reject("other.exr",Issue::ExrWindow);reject("short.exr",Issue::Exr);
    reject("sub.exr",Issue::ExrSampling);reject("piz.exr",Issue::ExrProfile);
}
