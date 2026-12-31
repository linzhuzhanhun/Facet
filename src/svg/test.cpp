#include "document.h"
#include <iostream>
#include <cmath>
using namespace svg;
#define CHECK(e) do {if(!(e)) throw std::runtime_error(#e);} while(0)
bool nearValue(double a,double b) {return std::abs(a-b)<1e-4;}
Document draw(std::string content) {return parse("<svg viewBox='0 0 100 100'>"+content+"</svg>");}
void reject(std::string content,Issue reason) {
    try {draw(content);}
    catch(const Error& e) {CHECK(e.issue==reason);return;}
    throw std::runtime_error("accepted "+content.substr(0,80));
}
int main() {
    auto doc=load("bracket.svg");
    CHECK(doc.paths==2 && doc.shapes.size()==8 && doc.groups==3 && !doc.inferred);
    CHECK(nearValue(doc.width*mm,160) && nearValue(doc.height*mm,80));
    auto b=doc.bounds;
    CHECK(nearValue(b.x0*mm,10) && nearValue(b.y0*mm,10) && nearValue(b.x1*mm,150) && nearValue(b.y1*mm,70));
    auto fit=render(doc,{mm*5,0,0});
    auto rgb=[&](int x,int y){return fit[y*width+x]&0xffffff;};
    CHECK(rgb(150,125)==0xffffff && rgb(110,125)==0xc6e5ea);
    CHECK(rgb(690,180)==0xffb363 && rgb(690,200)==0xffffff);
    CHECK(rgb(920,400)==0x30363e);
    auto meet=parse("<svg width='2in' height='72pt' viewBox='-5 -5 10 10'><circle r='3'/></svg>");
    CHECK(nearValue(meet.page({-5,-5}).x,48) && nearValue(meet.page({0,0}).y,48));
    auto none=parse("<svg width='192' height='96' viewBox='0 0 10 10' preserveAspectRatio='none'><rect width='10' height='5'/></svg>");
    CHECK(nearValue(none.bounds.x1,192) && nearValue(none.bounds.y1,48));
    auto transformed=draw("<g transform='translate(20,10) scale(2)' fill='red'><rect x='1' y='2' width='3' height='4' style='fill:#3f0'/></g>");
    CHECK(transformed.inferred && nearValue(transformed.bounds.x0,22) && nearValue(transformed.bounds.y1,22));
    CHECK(transformed.shapes[0].style.fill.rgb==0x33ff00);
    auto arc=draw("<path d='M10 50 A40 40 0 0 1 90 50'/>");
    CHECK(nearValue(arc.bounds.y0,10) && nearValue(arc.bounds.y1,50));
    auto smooth=draw("<path d='m10 40 q10 -20 20 0 t20 0 c2 3 4 5 10 0 s8 7 10 0 a5 3 45 01 10 10z'/>");
    auto& path=smooth.shapes[0].path;
    CHECK(nearValue(path[2].p.y,40+40./3) && nearValue(path[4].p.x,66) && nearValue(path[4].p.y,35));
    CHECK(path.back().op=='Z' && nearValue(path[path.size()-2].r.x,80));
    auto fill=draw("<path d='M0 0H90V90H0Z M10 10H80V80H10Z' fill='rgb(10,20,30)'/>");
    CHECK((render(fill,{})[30*width+30]&0xffffff)==0x0a141e);
    auto lines=draw("<line x2='50' y1='20' y2='20' stroke='red' stroke-width='4'/>");
    CHECK((render(lines,{})[20*width+10]&0xffffff)==0xff0000);
    Camera c{4,100,30};Point cursor{155,84};
    auto q=c.local(cursor);c.zoom(cursor,6);
    CHECK(nearValue(c.screen(q).x,cursor.x) && nearValue(c.screen(q).y,cursor.y));
    for(auto node:{"<script/>","<use href='file:///x'/>","<image/>","<g onclick='x'/>",
                   "<path fill='url(http://x)'/>","<?xml-stylesheet href='x'?>","&amp;"})
        reject(node,Issue::Unsafe);
    for(auto node:{"<text/>","<filter/>","<linearGradient/>","<style/>","<clipPath/>",
                   "<path d='M0 0L1 1' stroke-dasharray='1 2'/>","<g opacity='.5'/>"})
        reject(node,Issue::Unsupported);
    for(auto node:{"<path d='M1 2L'/>","<path d='M0 0 A1 1 0 2 0 4 5'/>","<g>","<path d='M nan 0'/>"})
        reject(node,Issue::Syntax);
    reject("<rect width='-1' height='2'/>",Issue::Size);
    reject("<g transform='scale(0)'/>",Issue::Size);
    std::string deep,huge="M0 0";
    for(int i=0;i<40;++i) deep+="<g>";
    for(int i=0;i<4100;++i) huge+="L1 1";
    reject(deep,Issue::Limit);
    reject("<path d='"+huge+"'/>",Issue::Limit);
    try {parse("<!DOCTYPE svg SYSTEM 'file:///x'><svg/>");CHECK(false);}
    catch(const Error& e){CHECK(e.issue==Issue::Unsafe);}
    reject("<g transform='scale(1000000)'/>",Issue::Limit);
    reject("<path d='M0 0L401 0'/>",Issue::Limit);
    reject(std::string(2*1024*1024,' '),Issue::Limit);
    std::string many;
    for(int i=0;i<3000;++i) many+="<g/>";
    reject(many,Issue::Limit);
    auto sweep=draw("<path d='M10 50 A40 40 0 0 0 90 50'/>");
    CHECK(nearValue(sweep.bounds.y1,90) && nearValue(sweep.bounds.y0,50));
    auto large=draw("<path d='M50 10 A40 40 0 1 1 10 50'/>");
    CHECK(nearValue(large.bounds.y1,90) && nearValue(large.bounds.x1,90));
    auto mirrored=draw("<g transform='matrix(-1 0 0 1 95 5)'><g transform='rotate(90 10 10)'><line x1='10' y1='10' x2='12' y2='10' stroke='blue'/></g></g>");
    CHECK(nearValue(mirrored.bounds.x0,85) && nearValue(mirrored.bounds.y1,17));
    auto clipped=parse("<svg width='50' height='100' viewBox='0 0 100 100' preserveAspectRatio='xMidYMid slice'><rect width='100' height='100'/></svg>");
    CHECK(nearValue(clipped.bounds.x0,-25) && nearValue(clipped.bounds.x1,75));
    CHECK((render(clipped,{})[40*width+60]&0xffffff)==0x30363e);
    std::cout<<"SVG OK\n";
}
