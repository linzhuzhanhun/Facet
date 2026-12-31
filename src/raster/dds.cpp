// DDS_HEADER and DDS_HEADER_DXT10, 2D slices and complete cubes; no packed host structs.
#include "texture_data.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace raster {
namespace {
void valid(bool ok) {if(!ok) throw Failure(Issue::Bad);}
void supported(bool ok) {if(!ok) throw Failure(Issue::Dds);}
uint32_t word(const uint8_t* p) {
    return p[0]|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
}
#include "third_party/bc7.inl"
#include "third_party/bc6.inl"
// BC6H endpoints and interpolation yield finite half values only.
float halfRGB(unsigned v) {
    unsigned mag=v&32767u;
    if(mag<1024) return (v&32768?-1.f:1.f)*float(mag)*0x1p-24f;
    uint32_t bits=((v&32768u)<<16)|((mag+0x1c000u)<<13);
    float f;
    std::memcpy(&f,&bits,4);
    return f;
}
void decodeBC6(Picture& p,const TextureData& d,const Level& l) {
    if(uint64_t(l.w)*l.h>8388608) throw Failure(Issue::HdrLimit);
    p.format=d.ktx?(d.zstd?"KTX2 Zstd BC6H":"KTX2 BC6H"):"DDS DX10 BC6H";
    p.layout=d.sign?"SF16":"UF16";
    if(d.ktx) {
        p.layout+=" "+d.transfer+" ";
        p.layout+=d.flipX?'l':'r';
        p.layout+=d.flipY?'u':'d';
    } else p.layout+=" TF ?";
    p.snorm=false;
    p.linear.resize(size_t(l.w)*l.h*3);
    p.minimum=65504.f;p.maximum=-65504.f;
    for(unsigned y=0;y<l.h;y+=4) for(unsigned x=0;x<l.w;x+=4) {
        unsigned short block[48];
        bcdec_bc6h_half(d.tile(l,x/4,y/4),block,12,d.sign);
        for(unsigned j=0;j<4 && y+j<l.h;++j) for(unsigned i=0;i<4 && x+i<l.w;++i) {
            unsigned u=d.flipX?l.w-1-x-i:x+i,v=d.flipY?l.h-1-y-j:y+j;
            for(unsigned c=0;c<3;++c) {
                float f=halfRGB(block[3*(4*j+i)+c]);
                p.linear[3*(v*l.w+u)+c]=f;
                p.minimum=std::min(p.minimum,f);
                p.maximum=std::max(p.maximum,f);
            }
        }
    }
}
constexpr uint32_t code(const char* p) {
    return unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16)|(unsigned(p[3])<<24);
}
using RGB=std::array<uint8_t,3>;
RGB expand(unsigned v) {
    unsigned r=v>>11,g=(v>>5)&63,b=v&31;
    return {uint8_t((r<<3)|(r>>2)),uint8_t((g<<2)|(g>>4)),uint8_t((b<<3)|(b>>2))};
}
struct Colors {
    RGB table[4]{};
    bool punch;
    uint32_t indices;
    Colors(const uint8_t* block,bool bc1) {
        unsigned endpoints=word(block),a=endpoints&65535,b=endpoints>>16;
        indices=word(block+4);
        punch=bc1 && a<=b;
        table[0]=expand(a);table[1]=expand(b);
        for(int c=0;c<3;++c) {
            int u=table[0][c],v=table[1][c];
            table[2][c]=uint8_t(punch?(u+v)/2:(2*u+v)/3);
            if(!punch) table[3][c]=uint8_t((u+2*v)/3);
        }
    }
};
// BC3 alpha and BC4/5 selectors are 16 little-endian three-bit values.
// Preserve pre-display precision for normalized signed and unsigned readout.
struct Ramp {
    double values[8]{};
    uint64_t indices=0;
    Ramp(const uint8_t* b,bool sign) {
        auto endpoint=[&](int x){return sign?std::max(-127,x>=128?x-256:x):x;};
        int a=endpoint(b[0]),z=endpoint(b[1]);
        double scale=sign?127.:255.;
        values[0]=a/scale;values[1]=z/scale;
        int n=a>z?7:5;
        for(int k=1;k<n;++k) values[k+1]=((n-k)*a+k*z)/(n*scale);
        if(n==5) {values[6]=sign?-1:0;values[7]=1;}
        for(int k=7;k>=2;--k) indices=(indices<<8)|b[k];
    }
    double at(int i) const {return values[(indices>>(3*i))&7];}
    uint8_t display(int i,bool sign) const {
        return uint8_t(std::lround(sign?(at(i)+1)*127.5:at(i)*255));
    }
};
}
namespace {
void dxgi(TextureData& d,unsigned id) {
    d.srgb=id==29 || id==72 || id==75 || id==78 || id==91 || id==93 || id==99;
    switch(id) {
    case 28:case 29:d.kind=Kind::RGBA;break;
    case 88:case 93:d.x=true;[[fallthrough]];
    case 87:case 91:d.kind=Kind::BGRA;break;
    case 71:case 72:d.kind=Kind::BC1;break;
    case 74:case 75:d.kind=Kind::BC2;break;
    case 77:case 78:d.kind=Kind::BC3;break;
    case 95:case 96:d.kind=Kind::BC6;d.sign=id==96;break;
    case 98:case 99:d.kind=Kind::BC7;break;
    case 80:case 81:d.kind=Kind::BC4;d.sign=id==81;break;
    case 83:case 84:d.kind=Kind::BC5;d.sign=id==84;break;
    default:throw Failure(Issue::Dds);
    }
}
void header(TextureData& d) {
    auto& b=d.file;
    valid(b.size()>=128);
    auto get=[&](unsigned pos){return word(b.data()+pos);};
    valid(get(0)==code("DDS ") && get(4)==124 && get(76)==32);
    unsigned flags=get(8),w=get(16),h=get(12),pf=get(80),count=get(28);
    valid(w && h && (flags&0x1006)==0x1006);
    if(w>8192 || h>8192 || uint64_t(w)*h>16777216 || b.size()>(72u<<20))
        throw Failure(Issue::Limit);
    constexpr unsigned completeCube=0xfe00;
    unsigned caps2=get(112);
    supported(!(flags&0x800000) && get(24)<=1 && !(caps2&~completeCube));
    valid(!caps2 || caps2==completeCube);
    if(caps2) d.faces=6;
    if(!(flags&0x20000)) {valid(count<=1);count=1;}
    valid(count>0 && count<=14);
    size_t offset=128;
    if(pf&4) {
        supported(!(pf&~5u));
        switch(get(84)) {
        case code("DX10"): {
            valid(b.size()>=148);
            offset=148;d.dx10=true;
            supported(get(132)==3 && !(get(136)&~4u));
            bool cube=(get(136)&4)!=0;
            valid(cube || !caps2);
            d.faces=cube?6:1;
            d.layers=get(140); // Number of cubes, not number of faces.
            valid(d.layers!=0);
            if(d.layers>2048/d.faces) throw Failure(Issue::Limit);
            unsigned alpha=get(144);
            supported(alpha==0 || alpha==1 || alpha==3);
            d.opaque=alpha==3;
            dxgi(d,get(128));
            if(d.kind==Kind::BC6) supported(alpha!=1 && pf==4);
            supported(alpha!=1 || (!d.x && d.kind!=Kind::BC4 && d.kind!=Kind::BC5));
            break;
        }
        case code("DXT1"):d.kind=Kind::BC1;break;
        case code("DXT3"):d.kind=Kind::BC2;break;
        case code("DXT5"):d.kind=Kind::BC3;break;
        case code("ATI1"):case code("BC4U"):d.kind=Kind::BC4;break;
        case code("BC4S"):d.kind=Kind::BC4;d.sign=true;break;
        case code("ATI2"):case code("BC5U"):d.kind=Kind::BC5;break;
        case code("BC5S"):d.kind=Kind::BC5;d.sign=true;break;
        default:throw Failure(Issue::Dds);
        }
    } else {
        supported((pf==64 || pf==65) && get(88)==32 && get(96)==0xff00);
        if(get(92)==255 && get(100)==0xff0000) d.kind=Kind::RGBA;
        else {supported(get(92)==0xff0000 && get(100)==255);d.kind=Kind::BGRA;}
        d.x=pf==64;
        supported(get(104)==(d.x?0u:0xff000000u));
    }
    valid(d.faces==1 || w==h);
    size_t start=offset;
    if(d.kind>=Kind::BC1) d.block=d.kind==Kind::BC1 || d.kind==Kind::BC4?8:16;
    for(unsigned i=0;i<count;++i) {
        size_t bytes=d.block?size_t((w+3)/4)*((h+3)/4)*d.block:size_t(w)*h*4;
        if(!i) {
            if(flags&8) supported(!d.block && get(20)==w*4);
            if(flags&0x80000) supported(d.block && get(20)==bytes);
        }
        valid(offset<=b.size() && bytes<=b.size()-offset);
        d.levels.push_back({w,h,offset});
        offset+=bytes;
        if(i+1<count) valid(w>1 || h>1);
        w=std::max(1u,w/2);h=std::max(1u,h/2);
    }
    d.stride=offset-start;
    valid(uint64_t(d.stride)*d.layers*d.faces==b.size()-start);
    if(d.kind==Kind::BC6)
        for(size_t pos=start;pos<b.size();pos+=16) valid(validBC6(b[pos]));
    // A zero BC7 mode prefix is reserved. Reject even in unselected slices.
    if(d.kind==Kind::BC7)
        for(size_t pos=start;pos<b.size();pos+=16) valid(b[pos]!=0);
}
void compressed(Picture& p,const TextureData& d,const Level& l) {
    for(unsigned y=0;y<l.h;y+=4) for(unsigned x=0;x<l.w;x+=4) {
        auto b=d.tile(l,x/4,y/4);
        auto pixels=[&](auto write) {
            for(unsigned j=0;j<4 && y+j<l.h;++j) for(unsigned k=0;k<4 && x+k<l.w;++k)
                write(int(4*j+k),p.rgba.data()+4*((y+j)*l.w+x+k));
        };
        if(d.kind==Kind::BC7) {
            uint8_t rgba[64];
            bcdec_bc7(b,rgba,16);
            if(!d.opaque && !(b[0]&15)) p.alpha=true; // modes 4..7 carry alpha
            pixels([&](int i,uint8_t* dst){std::memcpy(dst,rgba+4*i,4);});
        } else if(p.components<3) {
            Ramp r(b,d.sign),g(b+(p.components==2?8:0),d.sign);
            pixels([&](int i,uint8_t* dst) {
                dst[0]=r.display(i,d.sign);
                dst[1]=p.components==2?g.display(i,d.sign):0;
                dst[2]=0;dst[3]=255;
            });
        } else {
            Colors c(b+d.block-8,d.kind==Kind::BC1);
            Ramp alpha(b,false);
            pixels([&](int i,uint8_t* dst) {
                unsigned index=(c.indices>>(2*i))&3;
                std::memcpy(dst,c.table[index].data(),3);
                if(d.kind==Kind::BC2) dst[3]=uint8_t(((b[i/2]>>(4*(i%2)))&15)*17);
                else if(d.kind==Kind::BC3) dst[3]=alpha.display(i,false);
                else dst[3]=c.punch && index==3 && !d.opaque?0:255;
            });
        }
    }
}
}
Picture mip(const Picture& source,unsigned level) {
    return surface(source,level,source.layer,source.face);
}
Picture surface(const Picture& source,unsigned level,unsigned layer,unsigned face) {
    valid(bool(source.data));
    Picture p;
    p.data=source.data;
    auto& d=*p.data;
    auto l=d.location(level,layer,face);
    p.layer=layer;p.layers=d.layers;p.face=face;p.faces=d.faces;
    p.width=l.w;p.height=l.h;p.level=level;p.levels=unsigned(d.levels.size());
    p.bytes=d.ktx?d.sourceBytes:d.file.size();p.snorm=d.sign;
    p.bits=d.block?d.block/2:d.texel*8;
    if(d.kind==Kind::BC6) {decodeBC6(p,d,l);return p;}
    p.components=d.texel<3?d.texel:d.kind==Kind::BC4?1:d.kind==Kind::BC5?2:3;
    p.alpha=p.components==3 && !d.x && !d.opaque && d.kind!=Kind::BC7;
    p.alpha1=p.alpha && d.kind==Kind::BC1;
    p.padding=d.x || (d.opaque && p.components==3 && d.kind!=Kind::BC1);
    const char* names[]={"RGBA8","BGRA8","BC1","BC2","BC3","BC4","BC5","BC7"};
    p.format=d.dx10?"DDS DX10 ":"DDS ";
    p.format+=d.x?(d.kind==Kind::BGRA?"BGRX8":"RGBX8"):names[int(d.kind)];
    p.layout=d.sign?"SNORM":d.srgb?"UNORM sRGB":"UNORM";
    if(d.ktx) {
        p.format=d.zstd?"KTX2 Zstd ":"KTX2 ";
        p.format+=d.texel==1?"R8":d.texel==2?"RG8":names[int(d.kind)];
        if(d.kind==Kind::BC1) p.format+=d.opaque?" RGB":" RGBA";
        p.layout=(d.sign?"SNORM ":"UNORM ")+d.transfer+" ";
        p.layout+=d.flipX?'l':'r';
        p.layout+=d.flipY?'u':'d';
        p.padding=false;
        if(!d.basis.empty()) {p.transcoded=true;p.format="KTX2 "+d.basis;p.bits=0;}
    } else if(!d.dx10) p.layout+=" *";
    p.rgba.resize(size_t(l.w)*l.h*4);
    if(d.block) compressed(p,d,l);
    else if(d.texel<3) {
        auto src=d.file.data()+l.offset;
        for(size_t i=0;i<p.rgba.size();i+=4) {
            for(unsigned k=0;k<d.texel;++k) {
                int v=*src++;
                if(d.sign) v=int(std::lround((1+std::max(-127,v>=128?v-256:v)/127.)*127.5));
                p.rgba[i+k]=uint8_t(v);
            }
            p.rgba[i+3]=255;
        }
    }
    else {
        std::memcpy(p.rgba.data(),d.file.data()+l.offset,p.rgba.size());
        if(d.kind==Kind::BGRA) for(size_t i=0;i<p.rgba.size();i+=4) std::swap(p.rgba[i],p.rgba[i+2]);
    }
    // Orient the cropped image, never the padded BC block grid.
    if(d.flipX || d.flipY) {
        for(unsigned y=0;y<l.h;++y) for(unsigned x=0;x<l.w;++x) {
            unsigned i=y*l.w+x,j=(d.flipY?l.h-1-y:y)*l.w+(d.flipX?l.w-1-x:x);
            if(i<j) for(unsigned k=0;k<4;++k) std::swap(p.rgba[4*i+k],p.rgba[4*j+k]);
        }
    }
    return p;
}
Picture openDds(Bytes bytes) {
    auto data=std::make_shared<TextureData>();
    data->file=std::move(bytes);
    header(*data);
    Picture source;source.data=std::move(data);
    return mip(source,0);
}
std::array<double,2> sampleRG(const Picture& p,unsigned x,unsigned y) {
    valid(p.data && p.components<3 && p.level<p.data->levels.size());
    auto& d=*p.data;
    auto l=d.location(p.level,p.layer,p.face);
    valid(x<l.w && y<l.h);
    if(d.flipX) x=l.w-1-x;
    if(d.flipY) y=l.h-1-y;
    if(d.texel<3) {
        auto src=d.file.data()+l.offset+(y*l.w+x)*d.texel;
        auto value=[&](int v){return d.sign?std::max(-127,v>=128?v-256:v)/127.:v/255.;};
        return {value(src[0]),d.texel==2?value(src[1]):0.};
    }
    valid(d.kind==Kind::BC4 || d.kind==Kind::BC5);
    auto b=d.tile(l,x/4,y/4);
    int index=int(4*(y%4)+x%4);
    return {Ramp(b,d.sign).at(index),d.kind==Kind::BC5?Ramp(b+8,d.sign).at(index):0.};
}
}
