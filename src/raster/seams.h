#pragma once
#include "histogram.h"

namespace raster {
// Absolute differences of paired components, in the same units as the sampler.
struct Seams {
    struct Metrics {
        unsigned finite=0,invalid=0,line=0,channel=0;
        double sum=0,peak=0;
        void add(double a,double b,unsigned i,unsigned c) {
            if(!std::isfinite(a) || !std::isfinite(b)) {++invalid;return;}
            double d=std::abs(a-b);
            if(!finite || d>peak) {peak=d;line=i;channel=c;}
            sum+=d;++finite;
        }
        double mean() const {return finite?sum/finite:0;}
    };
    struct Axis {Metrics edge,band;unsigned depth=0;};
    Axis axis[2];
    unsigned cursor=0;
    int mode=-1;
    Histogram reader;
    void start(const Picture& p,int display) {
        reader.init(p);mode=display;cursor=0;
        axis[0]={{},{},std::min(4u,p.width/2)};
        axis[1]={{},{},std::min(4u,p.height/2)};
    }
    bool ready(const Picture& p) const {return mode>=0 && cursor==p.width+p.height;}
    void step(const Picture& p,int display) {
        if(mode!=display) start(p,display);
        if(ready(p)) return;
        using Clock=std::chrono::steady_clock;
        auto stop=Clock::now()+std::chrono::milliseconds(2);
        do {
            unsigned end=std::min(cursor+128,p.width+p.height);
            for(;cursor<end;++cursor) {
                bool vertical=cursor>=p.height;
                auto& t=axis[vertical];
                unsigned i=vertical?cursor-p.height:cursor;
                for(unsigned k=0;k<t.depth;++k) {
                    auto a=reader.values(p,vertical?k*p.width+i:i*p.width+k);
                    auto b=reader.values(p,vertical?(p.height-1-k)*p.width+i:(i+1)*p.width-1-k);
                    for(unsigned c=0;c<4;++c) {
                        if(!reader.available(p,c)) continue;
                        int selected=reader.gray && mode<4?0:mode;
                        if(selected==0?c==3:selected!=5 && int(c+1)!=selected) continue;
                        if(!k) t.edge.add(a[c],b[c],i,c);
                        t.band.add(a[c],b[c],i,c);
                    }
                }
            }
        } while(!ready(p) && Clock::now()<stop);
    }
};
}
