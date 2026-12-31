#pragma once
#include <raylib.h>
#include "scene.h"
#include "zh.h"
#include <stdexcept>
#include <set>
#include <fstream>
#include <cstring>
#include <algorithm>

namespace ui {
// Load only glyphs used by this document. No font is distributed with Facet.
struct Labels {
    Font font{};
    explicit Labels(const Scene& s,int pixelSize=28,const char* subset=nullptr) {
        std::set<int> codes;
        auto include=[&](const std::string& str) {
            int n=0;
            int* list=LoadCodepoints(str.c_str(),&n);
            for (int i=0;i<n && codes.size()<1536;++i) if (list[i]>127) codes.insert(list[i]);
            UnloadCodepoints(list);
        };
        if(subset)include(subset);else include(zh::corpus);
        for (auto& t:s.textures) {include(t.path);include(t.bindings);}
        for (auto& name:s.hierarchy) include(name);
        for (auto& clip:s.actions) include(clip.name);
        for (int i=32;i<127;++i) codes.insert(i);
        std::vector<int> glyphs(codes.begin(),codes.end());
#ifdef _WIN32
        const char* path="C:/Windows/Fonts/msyh.ttc";
        if (!FileExists(path)) path="C:/Windows/Fonts/simsun.ttc";
#else
        const char* path="/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc";
#endif
        std::ifstream file(path,std::ios::binary|std::ios::ate);
        if (!file || file.tellg()<32 || file.tellg()>64000000) return;
        std::vector<unsigned char> data(size_t(file.tellg()));
        file.seekg(0);
        if (!file.read((char*)data.data(),data.size())) return;
        if (!memcmp(data.data(),"ttcf",4)) {
            // raylib initializes face zero at byte 0. TTC table offsets are absolute.
            size_t offset=0;
            for (int i=12;i<16;++i) offset=offset*256+data[i];
            if (offset+12>data.size()) return;
            size_t bytes=12+16*(data[offset+4]*256+data[offset+5]);
            if (offset+bytes>data.size()) return;
            memmove(data.data(),data.data()+offset,bytes);
        }
        font=LoadFontFromMemory(".ttf",data.data(),int(data.size()),pixelSize,glyphs.data(),int(glyphs.size()));
        if (font.texture.id) {
            SetTextureFilter(font.texture,TEXTURE_FILTER_BILINEAR);
            for (auto c:glyphs) if (GetGlyphInfo(font,c).value!=c || (c>127 && GetGlyphInfo(font,c).advanceX==0 && !GetGlyphInfo(font,c).image.width))
                TraceLog(LOG_WARNING,"Missing glyph U+%04X",c);
        }
    }
    Labels(const Labels&)=delete;
    ~Labels() { if (font.texture.id && font.texture.id!=GetFontDefault().texture.id) UnloadFont(font); }
};
inline Font current{};
inline void text(const std::string& str,int x,int y,int size,Color color,int width=0) {
    size+=3;
    y-=2;
    if (width>0) BeginScissorMode(x,y,width,size+4);
    DrawTextEx(current,str.c_str(),{float(x),float(y)},float(size),0,color);
    if (width>0) EndScissorMode();
}
inline int length(const std::string& str,int size) {
    return int(MeasureTextEx(current,str.c_str(),float(size+3),0).x);
}
}
