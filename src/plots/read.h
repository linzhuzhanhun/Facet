#pragma once
#include "../dxf/drawing.h"
namespace plots {
inline bool drill(const std::string& e){return e==".drl"||e==".xln";}
inline bool accepts(const std::string& e){
    return drill(e)||e==".gbr"||e==".ger"||e==".gtl"||e==".gbl"||e==".gko"||e==".gm1";
}
dxf::Drawing read(std::istream&,bool drill);
}
