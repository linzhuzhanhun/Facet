#pragma once
#include "../measure.h"
#include <array>
#include <deque>
#include <sstream>
#include <locale>

namespace placement {
using Vec=std::array<double,3>;
using Mat=std::array<Vec,3>;
constexpr double rad=3.14159265358979323846/180.;
struct Pose {
    Vec position{},degrees{},scale{1,1,1};
    bool operator==(const Pose& b) const {
        return position==b.position && degrees==b.degrees && scale==b.scale;
    }
};
inline Vec axis(int i) {Vec a{};a[i]=1;return a;}
inline Vec mul(const Mat& m,Vec v) {
    Vec r{};
    for(int i=0;i<3;++i) for(int j=0;j<3;++j) r[i]+=m[i][j]*v[j];
    return r;
}
inline Mat compose(const Mat& a,const Mat& b) {
    Mat r{};
    for(int i=0;i<3;++i) for(int j=0;j<3;++j)
        for(int k=0;k<3;++k) r[i][j]+=a[i][k]*b[k][j];
    return r;
}
inline Mat rotation(Vec unit,double degrees) {
    double s=std::sin(degrees*rad),c=std::cos(degrees*rad);
    Mat m{};
    for(int i=0;i<3;++i) {
        for(int j=0;j<3;++j) m[i][j]=(1-c)*unit[i]*unit[j];
        m[i][i]+=c;
        m[i][(i+1)%3]-=s*unit[(i+2)%3];
        m[i][(i+2)%3]+=s*unit[(i+1)%3];
    }
    return m;
}
inline Mat xyz(Vec a) {
    return compose(rotation(axis(2),a[2]),compose(rotation(axis(1),a[1]),rotation(axis(0),a[0])));
}
inline Vec angles(const Mat& m) {
    double cy=std::hypot(m[0][0],m[1][0]);
    double x=cy>1e-10?std::atan2(m[2][1],m[2][2]):std::atan2(-m[1][2],m[1][1]);
    return {x/rad,std::atan2(-m[2][0],cy)/rad,cy>1e-10?std::atan2(m[1][0],m[0][0])/rad:0};
}
inline Vec worldTurn(Vec old,Vec unit,double degrees) {
    if(!degrees) return old;
    if(old==Vec{}) for(int i=0;i<3;++i) if(unit==axis(i)) {
        Vec result{};result[i]=degrees;return result;
    }
    return angles(compose(rotation(unit,degrees),xyz(old)));
}

struct Map {
    Mat m;
    Vec t;
    Point pivot;
    Map(const Pose& p,Point center):m(xyz(p.degrees)),t(p.position),pivot(center) {
        for(auto& row:m) for(int j=0;j<3;++j) row[j]*=p.scale[j];
    }
    // Work relative to the immutable original bounds center, in source units.
    Vec relative(Point a) const {
        auto v=mul(m,{a.x-pivot.x,a.y-pivot.y,a.z-pivot.z});
        for(int j=0;j<3;++j) v[j]+=t[j];
        return v;
    }
};
inline bool valid(const Pose& p,double span) {
    for(int i=0;i<3;++i) if(!(std::abs(p.position[i]/span)<=100 &&
        std::abs(p.degrees[i])<=360000 && p.scale[i]>=.001 && p.scale[i]<=100)) return false;
    return true;
}
inline bool parse(const std::string& s,double& value) {
    if(s.empty() || s.size()>16 || s.find_first_not_of("0123456789.-")!=s.npos) return false;
    std::istringstream input(s);
    input.imbue(std::locale::classic());
    return bool(input>>value) && input.eof() && std::isfinite(value);
}
struct History {
    Pose current;
    std::deque<Pose> undo;
    void commit(Pose next) {
        if(current==next) return;
        if(undo.size()==32) undo.pop_front();
        undo.push_back(current);current=next;
    }
    void back() {if(!undo.empty()) {current=undo.back();undo.pop_back();}}
};
}
