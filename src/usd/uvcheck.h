#pragma once
#include <algorithm>
#include <array>
#include <vector>
#include <cmath>
namespace usd::uvcheck {
using Point=std::array<double,2>;
using Tri=std::array<Point,3>;
inline double side(Point a,Point b,Point p) {
    return (b[0]-a[0])*(p[1]-a[1])-(b[1]-a[1])*(p[0]-a[0]);
}
inline bool contains(const Tri& t,Point p) {
    double a=side(t[0],t[1],t[2]);
    if(!a) return false;
    for(int i=0;i<3;++i) {
        double d=side(t[i],t[(i+1)%3],p);
        if(a>0?d<0:d>0) return false;
    }
    return true;
}
// A supporting edge with no vertex strictly inside separates the interiors.
// Shared edges and point contacts therefore do not count.
inline bool separated(const Tri& a,const Tri& b) {
    bool positive=side(a[0],a[1],a[2])>0;
    for(int i=0;i<3;++i) {
        bool inside=false;
        for(auto p:b) {
            double d=side(a[i],a[(i+1)%3],p);
            if(positive?d>0:d<0) {inside=true;break;}
        }
        if(!inside) return true;
    }
    return false;
}
struct Report {
    enum {Outside=1,Flat=2,Overlap=4};
    std::vector<unsigned char> flags;
    int outside=0,flat=0,overlap=0;
    bool incomplete=false;
    template<class Include,class Get>
    void run(int first,int end,Include include,Get get,int budget=200000) {
        *this={};
        flags.resize(end);
        struct Box {double lo,hi;int id;};
        std::vector<Box> boxes;
        for(int i=first;i<end;++i) if(include(i)) {
            auto t=get(i);
            double lo=t[0][0],hi=lo;
            for(auto p:t) {
                lo=std::min(lo,p[0]); hi=std::max(hi,p[0]);
                if(p[0]<0 || p[0]>1 || p[1]<0 || p[1]>1) flags[i]|=Outside;
            }
            if(flags[i]) ++outside;
            if(!side(t[0],t[1],t[2])) {flags[i]|=Flat;++flat;}
            else if(boxes.size()<32768) boxes.push_back({lo,hi,i});
            else incomplete=true;
        }
        std::sort(boxes.begin(),boxes.end(),[](Box a,Box b){return a.lo<b.lo;});
        for(size_t i=0;i<boxes.size();++i) {
            auto a=get(boxes[i].id);
            for(size_t j=i+1;j<boxes.size() && boxes[j].lo<boxes[i].hi;++j) {
                if(budget--<=0) {incomplete=true;return;}
                auto b=get(boxes[j].id);
                if(!separated(a,b) && !separated(b,a))
                    for(int k:{boxes[i].id,boxes[j].id}) if(!(flags[k]&Overlap)) {
                        flags[k]|=Overlap;
                        ++overlap;
                    }
            }
        }
    }
};
}
