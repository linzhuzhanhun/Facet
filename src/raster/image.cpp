#include "image.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <cstring>
#ifdef FACET_RASTER_CODEC
#include <zlib.h>
extern "C" int facet_pixels(int,const unsigned char*,size_t,unsigned*,unsigned char*,size_t);
#endif

namespace raster {
namespace {
constexpr size_t maxBytes=72u<<20;
void check(bool ok,Issue reason=Issue::Bad) {if(!ok) throw Failure(reason);}
void supported(bool ok) {check(ok,Issue::Unsupported);}
void allocate(Picture& p,unsigned w,unsigned h) {
    check(w && h);
    check(w<=8192 && h<=8192 && uint64_t(w)*h<=16777216,Issue::Limit);
    p.width=w;p.height=h;
    p.rgba.resize(size_t(w)*h*4);
}
uint32_t le(const Bytes& b,size_t pos,int n=4) {
    check(pos<=b.size() && b.size()-pos>=unsigned(n));
    uint32_t v=0;
    for(int i=n-1;i>=0;--i) v=v*256+b[pos+i];
    return v;
}
void store(Picture& p,unsigned x,unsigned y,const uint8_t* src,unsigned stride,bool gray=false) {
    auto dst=p.rgba.data()+4*(p.width*y+x);
    dst[0]=src[gray?0:2];dst[1]=src[gray?0:1];dst[2]=src[0];
    dst[3]=(p.alpha || p.padding)?src[stride-1]:255;
}
void tga(Picture& p,const Bytes& b) {
    check(b.size()>=18);
    unsigned type=b[2],desc=b[17],depth=b[16],attr=desc&15;
    bool gray=type==3 || type==11,rle=type==10 || type==11;
    supported(!b[1] && !(desc&192) && (gray || type==2 || type==10));
    supported(gray?(depth==8 || depth==16):(depth==24 || depth==32));
    bool extra=depth==(gray?16:32);
    supported(!attr || (extra && attr==8));
    p.alpha=attr==8;
    size_t pos=18+b[0],end=b.size();
    if(end>=26 && !std::memcmp(b.data()+end-18,"TRUEVISION-XFILE.",18)) {
        end-=26;
        supported(!le(b,end+4)); // No developer directory.
        auto ex=le(b,end);
        if(ex) {
            check(ex<=end && end-ex==495 && le(b,ex,2)==495);
            supported(!le(b,ex+482) && !le(b,ex+486) && !le(b,ex+490));
            auto kind=b[ex+494];
            supported((kind<=1 && !attr) || (kind==3 && extra && attr==8));
            end=ex;
        }
    }
    check(pos<=end);
    unsigned w=le(b,12,2),h=le(b,14,2),stride=depth/8;
    uint64_t total=uint64_t(w)*h;
    check(total<=16777216 && w<=8192 && h<=8192,Issue::Limit);
    if(!rle) check(total*stride==end-pos);
    allocate(p,w,h);
    p.bits=depth;p.padding=extra && !p.alpha;
    p.format=rle?"TGA RLE":"TGA";
    p.layout=gray?"Y":"BGR";
    p.layout+=p.alpha?"A":p.padding?"X":"";
    p.layout+=(desc&32)?" / T":" / B";
    p.layout+=(desc&16)?"R":"L";
    for(unsigned i=0;i<total;) {
        check(pos<end);
        unsigned code=rle?b[pos++]:0,count=(code&127)+1;
        bool repeat=code&128;
        check(count<=total-i && (repeat?1:count)*stride<=end-pos);
        for(unsigned k=0;k<count;++k,++i) {
            unsigned x=i%w,y=i/w;
            store(p,desc&16?w-1-x:x,desc&32?y:h-1-y,b.data()+pos,stride,gray);
            if(!repeat) pos+=stride;
        }
        if(repeat) pos+=stride;
    }
    check(pos==end);
}
void bmp(Picture& p,const Bytes& b) {
    check(b.size()>=54 && le(b,0,2)==0x4d42 && le(b,2)==b.size() && le(b,26,2)==1);
    unsigned header=le(b,14),pos=le(b,10),w=le(b,18),h=le(b,22);
    supported(header==40 || header==108 || header==124);
    check(pos>=14+header && pos<=b.size() && w<=0x7fffffff);
    bool top=h>0x7fffffff;
    if(top) h=0u-h;
    unsigned depth=le(b,28,2),encoding=le(b,30);
    supported(depth==24 || depth==32);
    if(encoding) {
        supported(encoding==3 && depth==32 && pos>=66);
        supported(le(b,54)==0xff0000 && le(b,58)==0xff00 && le(b,62)==0xff);
        if(header>=108) {
            supported(!le(b,66) || le(b,66)==0xff000000);
            p.alpha=le(b,66)!=0;
        }
    }
    p.padding=depth==32 && !p.alpha;
    check(w<=8192 && h<=8192 && uint64_t(w)*h<=16777216,Issue::Limit);
    unsigned step=depth/8,row=(w*step+3)&~3u;
    check(row*h<=b.size()-pos && (!le(b,34) || le(b,34)==row*h));
    allocate(p,w,h);
    p.bits=depth;p.format="BMP";p.layout=p.alpha?"BGRA":p.padding?"BGRX":"BGR";
    p.layout+=top?" / TL":" / BL";
    for(unsigned y=0;y<h;++y) for(unsigned x=0;x<w;++x)
        store(p,x,top?y:h-1-y,b.data()+pos+row*y+x*step,step);
}
#ifdef FACET_RASTER_CODEC
// Validate all chunk lengths and CRCs, then omit ancillary metadata in place.
// This keeps compressed profiles/text out of libpng and preserves sample values.
void pngChunks(Picture& p,Bytes& b) {
    check(b.size()>=33 && !std::memcmp(b.data(),"\211PNG\r\n\032\n",8));
    auto big=[&](size_t i) {
        return (unsigned(b[i])<<24)|(unsigned(b[i+1])<<16)|(unsigned(b[i+2])<<8)|b[i+3];
    };
    size_t out=8;
    unsigned chunks=0;
    bool data=false,closed=false,transparent=false;
    for(size_t pos=8;pos<b.size();) {
        check(++chunks<=8192,Issue::Limit);
        check(b.size()-pos>=12);
        unsigned n=big(pos);
        check(n<=b.size()-pos-12);
        std::string tag((char*)b.data()+pos+4,4);
        for(char c:tag) check((c>='A' && c<='Z') || (c>='a' && c<='z'));
        check(crc32(0,b.data()+pos+4,n+4)==big(pos+8+n));
        if(chunks==1) {
            check(tag=="IHDR" && n==13);
            supported((b[24]==8 || b[24]==16) && b[28]<=1);
            check(!b[26] && !b[27] && big(16) && big(20));
            switch(b[25]) {
            case 0:p.layout="Y";p.bits=8;break;
            case 2:p.layout="RGB";p.bits=24;break;
            case 3:check(b[24]==8);p.layout="INDEX";p.bits=8;break;
            case 4:p.layout="YA";p.bits=16;break;
            case 6:p.layout="RGBA";p.bits=32;break;
            default:throw Failure(Issue::Unsupported);
            }
            if(b[24]==16) {
                check(uint64_t(big(16))*big(20)<=8388608,Issue::PngLimit);
                p.bits*=2;
                p.layout+="16";
            }
            if(b[28]) p.layout+=" Adam7";
            check(big(16)<=8192 && big(20)<=8192 && uint64_t(big(16))*big(20)<=16777216,Issue::Limit);
        } else check(tag!="IHDR");
        supported(tag!="acTL" && tag!="fcTL" && tag!="fdAT");
        if(tag=="IDAT") {check(!closed);data=true;}
        else if(data) closed=true;
        if(tag=="tRNS") {check(!transparent && !data);transparent=true;p.layout+=" + tRNS";}
        if(tag[0]<'a' || tag=="tRNS") {
            std::memmove(b.data()+out,b.data()+pos,n+12);
            out+=n+12;
        }
        pos+=n+12;
        if(tag=="IEND") {
            check(pos==b.size() && !n && data);
            b.resize(out);
            return;
        }
    }
    throw Failure(Issue::Bad);
}
void compressed(Picture& p,Bytes& b,bool png) {
    if(png) pngChunks(p,b);
    else check(b.size()>=4 && le(b,0,2)==0xd8ff && le(b,b.size()-2,2)==0xd9ff);
    unsigned meta[4]={};
    auto run=[&](uint8_t* dest,size_t capacity) {
        int result=facet_pixels(png,b.data(),b.size(),meta,dest,capacity);
        check(!result,result==10?Issue::Limit:result==20?Issue::Unsupported:Issue::Bad);
    };
    run(nullptr,0);
    allocate(p,meta[0],meta[1]);
    if(png && b[24]==16) {
        p.rgba16.resize(p.rgba.size());
        auto raw=reinterpret_cast<unsigned char*>(p.rgba16.data());
        run(raw,p.rgba16.size()*2);
        // libpng returns network byte order unless swap is explicitly enabled.
        for(size_t i=0;i<p.rgba16.size();++i) {
            unsigned value=unsigned(raw[2*i])*256+raw[2*i+1];
            p.rgba16[i]=uint16_t(value);
            p.rgba[i]=uint8_t((value+128)/257);
        }
    } else run(p.rgba.data(),p.rgba.size());
    p.alpha=meta[2]!=0;p.format=png?"PNG":"JPEG";
    if(!png) {p.bits=meta[3]*8;p.layout=meta[3]==1?"Y":"3 x 8 -> RGB";}
}
#endif
}
Picture decode(Bytes b,const std::string& ext) {
    Picture p;
    p.bytes=b.size();
    check(!b.empty());
    check(p.bytes<=maxBytes,Issue::Limit);
    supported(accepts(ext));
    if(ext==".exr") {
#ifdef FACET_EXR
        return openExr(b);
#else
        throw Failure(Issue::ExrOff);
#endif
    }
    if(ext==".hdr") return openHdr(b);
    if(ext==".ktx2") return openKtx(std::move(b));
    if(ext==".dds") return openDds(std::move(b));
    if(ext==".tga") tga(p,b);
    else if(ext==".bmp") bmp(p,b);
#ifdef FACET_RASTER_CODEC
    else compressed(p,b,ext==".png");
#else
    else throw Failure(Issue::Codec);
#endif
    return p;
}
Picture load(const std::string& path,const std::string& ext) {
    auto file=std::filesystem::u8path(path);
    check(std::filesystem::is_regular_file(file),Issue::Read);
    auto size=std::filesystem::file_size(file);
    check(size<=maxBytes,Issue::Limit);
    Bytes b(size);
    std::ifstream f(file,std::ios::binary);
    check(f && f.read(reinterpret_cast<char*>(b.data()),size) && f.peek()==EOF,Issue::Read);
    return decode(std::move(b),ext);
}
}
