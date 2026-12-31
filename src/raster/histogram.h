#pragma once
#include "image.h"
#include <algorithm>
#include <cmath>
#include <chrono>

namespace raster {
struct Region {
    unsigned x=0,y=0,w=0,h=0;
    static Region drag(unsigned a,unsigned b,unsigned c,unsigned d) {
        return {std::min(a,c),std::min(b,d),std::max(a,c)-std::min(a,c)+1,std::max(b,d)-std::min(b,d)+1};
    }
    static unsigned pixel(float pos,float start,float zoom,unsigned n) {
        return unsigned(std::clamp((pos-start)/zoom,0.f,float(n-1)));
    }
};
struct Histogram {
    enum Target {Low,High,Negative,Above,Special,Count};
    static constexpr unsigned none=~0u;
    struct Channel {
        std::array<unsigned,256> bins{};
        unsigned finite=0,nan=0,plus=0,minus=0,negative=0,above=0,left=0,right=0;
        double min=0,max=0,sum=0,correction=0;
        unsigned first[Count]={none,none,none,none,none};
        void byte(unsigned v,unsigned i) {
            ++bins[v];
            if(!finite || v<min) {min=v;first[Low]=i;}
            if(!finite || v>max) {max=v;first[High]=i;}
            ++finite;
            sum+=v; // max image sum < 2^32
            left+=v==0;right+=v==255;
        }
        void add(double v,unsigned i,double lo,double hi) {
            if(!std::isfinite(v)) {
                if(first[Special]==none) first[Special]=i;
                if(std::isnan(v)) ++nan;
                else if(v<0) ++minus;
                else ++plus;
                return;
            }
            if(!finite || v<min) {min=v;first[Low]=i;}
            if(!finite || v>max) {max=v;first[High]=i;}
            ++finite;
            // Compensated sum for large opposing float values.
            double t=sum+v;
            correction+=std::abs(sum)>=std::abs(v)?(sum-t)+v:(v-t)+sum;
            sum=t;
            if(v<0) {if(!negative) first[Negative]=i; ++negative;}
            if(v>hi) {if(!above) first[Above]=i; ++above;}
            left+=v==lo;right+=v==hi;
            if(v>=lo && v<=hi)
                ++bins[hi==65535?(unsigned(v)>>8):hi==255?unsigned(v):std::min(255u,unsigned((v-lo)*256/(hi-lo)))];
        }
        double mean() const {return (sum+correction)/finite;}
    };
    Channel channels[4];
    unsigned done=0,total=0,selected=0,hit=none,search=none;
    Target target=Low;
    bool gray=false,normalized=false;
    double lo=0,hi=255;
    Region area;
    unsigned partial=0,hidden=0;
    unsigned index(const Picture& p,unsigned i) const {
        if(area.w==p.width) return area.y*p.width+i;
        return (area.y+i/area.w)*p.width+area.x+i%area.w;
    }
    void init(const Picture& p,Region r={}) {
        *this=Histogram{};
        if(!r.w && !r.h) r={0,0,p.width,p.height};
        if(!r.w || !r.h || r.x>=p.width || r.y>=p.height ||
           r.w>p.width-r.x || r.h>p.height-r.y) throw Failure(Issue::Bad);
        area=r;total=r.w*r.h;
        gray=(p.exr && p.components==1) || (!p.data && p.layout.rfind("Y",0)==0);
        normalized=p.linear.empty() && p.components<3;
        lo=p.snorm?-1:0;
        hi=!p.rgba16.empty()?65535:normalized || !p.linear.empty()?1:255;
    }
    bool available(const Picture& p,unsigned c) const {
        return c==3?p.alpha:c<(gray?1:p.components);
    }
    std::array<double,4> values(const Picture& p,unsigned i) const {
        i=index(p,i);
        if(!p.rgba16.empty()) {
            auto v=p.rgba16.data()+4*i;
            return {double(v[0]),double(v[1]),double(v[2]),double(v[3])};
        }
        if(normalized) {
            auto v=sampleRG(p,i%p.width,i/p.width);
            return {v[0],v[1],0,0};
        }
        if(!p.linear.empty()) {
            auto v=p.linear.data()+i*(p.alpha?4:3);
            return {v[0],v[1],v[2],p.alpha?v[3]:0.};
        }
        auto v=p.rgba.data()+4*i;
        return {double(v[0]),double(v[1]),double(v[2]),double(v[3])};
    }
    void clear() {hit=search=none;}
    void locate(Target kind) {
        if(done!=total) return;
        auto first=channels[selected].first[kind];
        if(kind==target && hit!=none && hit+1<total) search=hit+1;
        else {search=none;hit=first;}
        target=kind;
    }
    bool busy() const {return done<total || search!=none;}
    void step(const Picture& p) {
        if(!busy()) return;
        using Clock=std::chrono::steady_clock;
        auto stop=Clock::now()+std::chrono::milliseconds(3);
        do {
            if(done<total) {
                unsigned end=std::min(total,done+2048);
                if(hi==255) {
                    while(done<end) {
                        unsigned stopRow=std::min(end,done+area.w-done%area.w);
                        auto v=p.rgba.data()+4*index(p,done);
                        for(;done<stopRow;++done,v+=4) {
                            channels[0].byte(v[0],done);
                            if(!gray) {
                                channels[1].byte(v[1],done);
                                channels[2].byte(v[2],done);
                            }
                            if(p.alpha) {
                                channels[3].byte(v[3],done);
                                if(!v[3]) hidden+=bool(v[0]|v[1]|v[2]);
                            }
                        }
                    }
                    if(p.alpha) partial=done-channels[3].left-channels[3].right;
                } else for(;done<end;++done) {
                    auto a=values(p,done);
                    if(p.alpha) {
                        partial+=a[3]>0 && a[3]<hi;
                        if(a[3]==0) for(unsigned c=0;c<p.components;++c)
                            if(std::isfinite(a[c]) && a[c]!=0) {++hidden;break;}
                    }
                    for(unsigned c=0;c<4;++c) if(available(p,c)) channels[c].add(a[c],done,lo,hi);
                }
            } else {
                auto& s=channels[selected];
                unsigned end=std::min(total,search+2048);
                for(;search<end;++search) {
                    double v=values(p,search)[selected];
                    if(!std::isfinite(v)?target==Special:
                       target==Low?v==s.min:target==High?v==s.max:target==Negative?v<0:target==Above && v>hi) {
                        hit=search;search=none;return;
                    }
                }
                if(search==total) {hit=s.first[target];search=none;}
            }
        } while(busy() && Clock::now()<stop);
    }
};
}
