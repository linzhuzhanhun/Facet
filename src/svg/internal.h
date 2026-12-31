#pragma once
#include "document.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <string_view>
namespace svg {
using Text=std::string_view;
inline void require(bool ok,Issue issue=Issue::Syntax) {if(!ok) throw Error(issue);}
constexpr double pi=3.141592653589793;
inline Text trim(Text s) {
    auto i=s.find_first_not_of(" \t\r\n");
    return i==s.npos?Text{}:s.substr(i,s.find_last_not_of(" \t\r\n")-i+1);
}
struct Numbers {
    Text s;
    bool after=false;
    bool more() {s=trim(s);return !s.empty();}
    void before() {
        require(more());
        if(s.front()==',') {require(after);s.remove_prefix(1);require(more());}
        after=true;
    }
    double get() {
        before();
        if(s.front()=='+') {s.remove_prefix(1);require(!s.empty() && s.front()!='-');}
        double v;
        auto end=s.data()+s.size();
        auto result=std::from_chars(s.data(),end,v);
        require(result.ec==std::errc{} && std::isfinite(v));
        require(std::abs(v)<=1e7,Issue::Limit);
        s.remove_prefix(result.ptr-s.data());
        return v;
    }
    bool flag() {
        before();
        require(s.front()=='0'||s.front()=='1');
        bool b=s.front()=='1';s.remove_prefix(1);return b;
    }
};
inline Point operator+(Point a,Point b){return {a.x+b.x,a.y+b.y};}
inline Point operator-(Point a,Point b){return {a.x-b.x,a.y-b.y};}
inline Point operator*(Point a,double k){return {a.x*k,a.y*k};}
struct Path {
    Shape& shape;
    unsigned& total;
    Point p{},start{};
    void push(char op,Point a={},Point b={},Point c={}) {
        require(++total<=24000 && shape.path.size()<4096,Issue::Limit);
        shape.path.push_back({op,a,b,c});
        p=op=='C'?c:op=='Z'?start:a;
        if(op=='M') start=p;
    }
    void arc(double rx,double ry,double angle,bool large,bool sweep,Point end);
    void read(Text data);
};
void bounds(Document&);
}
