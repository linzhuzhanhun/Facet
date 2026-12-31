#include "image.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <locale>
#include <sstream>

namespace raster {
namespace {
void require(bool ok,Issue why=Issue::Bad) {if(!ok) throw Failure(why);}
struct Input {
    const Bytes& b;
    size_t pos=0;
    uint8_t get() {require(pos<b.size());return b[pos++];}
    std::string line() {
        std::string s;
        for(;;) {
            require(pos<65536 && s.size()<4096,Issue::HdrLimit);
            auto c=get();
            if(c=='\n') break;
            require(c>=32 || c=='\t' || c=='\r');
            s+=char(c);
        }
        if(!s.empty() && s.back()=='\r') s.pop_back();
        require(s.find('\r')==s.npos);
        return s;
    }
    bool marker() const {
        return b.size()-pos>=4 && b[pos]==2 && b[pos+1]==2 && b[pos+2]<128;
    }
    void scan(Bytes& row,unsigned n,bool rle) {
        if(!rle) {
            require(n<8 || !marker());
            require(row.size()<=b.size()-pos);
            std::copy_n(b.data()+pos,row.size(),row.data());
            pos+=row.size();
            return;
        }
        require(marker());
        pos+=2;
        unsigned length=get()*256u;
        require(length+get()==n);
        for(unsigned c=0;c<4;++c) {
            unsigned x=0;
            while(x<n) {
                unsigned tag=get(),count=tag>128?tag-128:tag;
                require(count && count<=n-x);
                uint8_t value=tag>128?get():0;
                for(unsigned i=0;i<count;++i) row[4*(x++)+c]=tag>128?value:get();
            }
        }
    }
};
unsigned index(const std::string& axis,unsigned n,unsigned i) {
    return (axis=="+X" || axis=="-Y")?i:n-1-i;
}
}
Picture openHdr(const Bytes& b) {
    require(b.size()<=(72u<<20),Issue::HdrLimit);
    Input in{b};
    auto magic=in.line();
    require(magic=="#?RADIANCE" || magic=="#?RGBE",Issue::Hdr);
    bool format=false;
    for(;;) {
        auto line=in.line();
        if(line.empty()) break;
        if(line.rfind("FORMAT=",0)==0) {
            require(!format && line=="FORMAT=32-bit_rle_rgbe",Issue::Hdr);
            format=true;
        }
    }
    require(format,Issue::Hdr);
    std::istringstream header(in.line());
    header.imbue(std::locale::classic());
    std::string slow,fast,extra;
    int a=0,bn=0;
    require(bool(header>>slow>>a>>fast>>bn) && !(header>>extra));
    auto axis=[](const std::string& s){return s=="+X"||s=="-X"||s=="+Y"||s=="-Y";};
    require(axis(slow) && axis(fast) && slow[1]!=fast[1] && a>0 && bn>0);
    require(a<=8192 && bn<=8192 && uint64_t(a)*bn<=8388608,Issue::HdrLimit);
    unsigned lines=a,n=bn;
    bool vertical=slow[1]=='Y',rle=n>=8 && in.marker();
    size_t pixels=size_t(n)*lines;
    if(!rle) require(b.size()-in.pos==4*pixels);
    Picture p;
    p.width=vertical?n:lines;p.height=vertical?lines:n;
    p.bytes=b.size();p.bits=32;p.format="HDR RGBE";
    p.layout=(rle?"RLE ":"flat ")+slow+" "+fast;
    p.linear.resize(3*pixels);
    p.minimum=std::numeric_limits<float>::max();
    Bytes row(4*n);
    for(unsigned i=0;i<lines;++i) {
        in.scan(row,n,rle);
        for(unsigned j=0;j<n;++j) {
            auto v=row.data()+4*j;
            // Old repeat tokens cannot be interpreted as flat samples.
            require(rle || v[0]!=1 || v[1]!=1 || v[2]!=1,Issue::Hdr);
            unsigned u=index(slow,lines,i),w=index(fast,n,j);
            size_t offset=3*(vertical?u*p.width+w:w*p.width+u);
            // Radiance colr_color uses the midpoint of each mantissa bin.
            double scale=v[3]?std::ldexp(1.0,int(v[3])-136):0;
            for(unsigned c=0;c<3;++c) {
                float f=float((v[c]+0.5)*scale);
                require(std::isfinite(f));
                p.linear[offset+c]=f;
                p.minimum=std::min(p.minimum,f);
                p.maximum=std::max(p.maximum,f);
            }
        }
    }
    require(in.pos==b.size());
    return p;
}
}
