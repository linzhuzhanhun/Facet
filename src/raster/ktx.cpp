// KTX 2.0: strict single basic DFD, tightly packed 2D levels, global data only for BasisLZ.
#include "texture_data.h"
#include <algorithm>
#include <cstring>
#ifdef FACET_KTX_ZSTD
#include <zstd.h>
#endif

namespace raster {
#ifdef FACET_BASIS
Bytes runBasis(const Bytes&,size_t);
#endif
namespace {
constexpr size_t budget=72u<<20;
void check(bool ok,Issue why=Issue::Bad) {if(!ok) throw Failure(why);}
void dfd(bool ok) {check(ok,Issue::KtxDfd);}
void meta(bool ok) {check(ok,Issue::KtxMeta);}
struct Reader {
    const Bytes& b;
    uint32_t u(size_t pos) const {
        check(pos<=b.size() && b.size()-pos>=4);
        return b[pos]|(uint32_t(b[pos+1])<<8)|(uint32_t(b[pos+2])<<16)|(uint32_t(b[pos+3])<<24);
    }
    uint64_t wide(size_t pos) const {return u(pos)|(uint64_t(u(pos+4))<<32);}
    size_t align(size_t pos,unsigned n) const {
        while(pos%n) {check(pos<b.size() && b[pos]==0);++pos;}
        return pos;
    }
};
#ifdef FACET_BASIS
// Restrict Basis files to still-image RGB/RGBA profiles produced by ktx create.
// Validate the complete directory and SGD before entering the optional worker.
size_t basisDirectory(TextureData& t,const Reader& r,size_t pos,unsigned levels) {
    const auto& b=r.b;
    unsigned scheme=r.u(44),slices=t.layers*t.faces,w=r.u(20),h=r.u(24);
    size_t at=r.u(48),len=r.u(52);
    bool etc=scheme==1;
    check(r.u(40) && levels*slices<=4096 && b.size()<=(32u<<20),Issue::Limit);
    dfd(len==(etc && len==60?60u:44u) && r.u(at)==len && !r.u(at+4));
    dfd(r.u(at+8)==(2u|((len-4)<<16)) && r.u(at+16)==0x303 && !r.u(at+24));
    check(b[at+12]==(etc?163:166),Issue::Ktx);
    unsigned tf=b[at+14];
    dfd(!b[at+15] && b[at+13]<=1 && (tf==1 || tf==2));
    t.srgb=tf==2;
    t.transfer=t.srgb?"sRGB":"LIN";
    t.transfer+=b[at+13]?"/709":"/?";
    auto sample=[&](size_t off,uint32_t id) {
        dfd(r.u(off)==id && !r.u(off+4) && !r.u(off+8) && r.u(off+12)==0xffffffffu);
    };
    bool alpha=etc?len==60:r.u(at+28)==0x037f0000;
    t.opaque=!alpha;
    t.basis=etc?"ETC1S/BasisLZ":scheme?"UASTC Zstd":"UASTC";
    dfd(r.u(at+20)==(etc?(alpha?0x808u:8u):16u));
    sample(at+28,etc?0x3f0000:alpha?0x037f0000:0x7f0000);
    if(etc && alpha) {
        unsigned channel=r.u(at+44);
        // libktx 4.4.2 writes the ETC1S alpha sample without the optional linear qualifier.
        sample(at+44,tf==2 && channel==0x1f3f0040?channel:0x0f3f0040);
    }
    size_t desc=0;
    if(etc) {
        pos=r.align(pos,8);
        auto bytes=r.wide(72);
        check(r.wide(64)==pos && bytes>=20 && bytes<=b.size()-pos);
        uint32_t counts=r.u(pos);
        check((counts&65535) && (counts>>16) && r.u(pos+4) && r.u(pos+8) && r.u(pos+12));
        check(!r.u(pos+16) && bytes==20ull+20ull*slices*levels+r.u(pos+4)+r.u(pos+8)+r.u(pos+12));
        desc=pos+20;
        pos+=size_t(bytes);
    } else check(!r.wide(64) && !r.wide(72));
    size_t total=0;
    for(unsigned i=0;i<levels;++i) {
        size_t slice=size_t(w)*h*4;
        check(slice<=((48u<<20)-total)/slices,Issue::Limit);
        t.levels.push_back({w,h,total,slice});
        total+=slice*slices;
        size_t idx=80+24*i;
        auto n=r.wide(idx+8);
        check(n && n<=b.size());
        if(etc) {
            check(!r.wide(idx+16));
            uint64_t cursor=0;
            for(unsigned j=0;j<slices;++j,desc+=20) {
                check(!r.u(desc),Issue::Ktx); // no predictive frames
                check(r.u(desc+4)==cursor && r.u(desc+8));
                cursor+=r.u(desc+8);
                if(alpha) {
                    check(r.u(desc+12)==cursor && r.u(desc+16));
                    cursor+=r.u(desc+16);
                } else check(!r.u(desc+12) && !r.u(desc+16));
                check(cursor<=n);
            }
            check(cursor==n);
        } else {
            uint64_t raw=uint64_t((w+3)/4)*((h+3)/4)*16*slices;
            check(r.wide(idx+16)==raw && (scheme || n==raw));
        }
        if(i+1<levels) check(w>1 || h>1);
        w=std::max(1u,w/2);h=std::max(1u,h/2);
    }
    for(unsigned j=levels;j;--j) {
        size_t idx=80+24*(j-1);
        if(!scheme) pos=r.align(pos,16);
        auto n=r.wide(idx+8);
        check(r.wide(idx)==pos && n<=b.size()-pos);
#ifdef FACET_KTX_ZSTD
        if(scheme==2) {
            auto src=b.data()+pos;
            check(n>=4 && r.u(pos)==0xfd2fb528 && !ZSTD_getDictID_fromFrame(src,n));
            auto size=ZSTD_getFrameContentSize(src,n);
            check((size==ZSTD_CONTENTSIZE_UNKNOWN || size==r.wide(idx+16)) &&
                  ZSTD_findFrameCompressedSize(src,n)==n);
        }
#endif
        pos+=size_t(n);
    }
    check(pos==b.size());
    return total;
}
#endif
void descriptor(TextureData& t,const Reader& r,unsigned vk,size_t pos,unsigned length) {
    unsigned model=1;
    t.srgb=vk==15 || vk==22 || vk==43 || vk==50 || vk==132 || vk==134 ||
           vk==136 || vk==138 || vk==146;
    t.sign=vk==10 || vk==17 || vk==140 || vk==142;
    switch(vk) {
    case 9:case 10:case 15:t.texel=1;break;
    case 16:case 17:case 22:t.texel=2;break;
    case 37:case 43:break;
    case 44:case 50:t.kind=Kind::BGRA;break;
    case 131:case 132:t.opaque=true;[[fallthrough]];
    case 133:case 134:model=128;t.kind=Kind::BC1;t.block=8;break;
    case 135:case 136:model=129;t.kind=Kind::BC2;t.block=16;break;
    case 137:case 138:model=130;t.kind=Kind::BC3;t.block=16;break;
    case 139:case 140:model=131;t.kind=Kind::BC4;t.block=8;break;
    case 141:case 142:model=132;t.kind=Kind::BC5;t.block=16;break;
    case 143:case 144:model=133;t.kind=Kind::BC6;t.block=16;t.sign=vk==144;break;
    case 145:case 146:model=134;t.kind=Kind::BC7;t.block=16;break;
    default:throw Failure(Issue::Ktx);
    }
    unsigned samples=t.block?(model==129 || model==130 || model==132?2:1):t.texel;
    dfd(length==28+16*samples && length<=r.b.size()-pos && r.u(pos)==length);
    dfd(!r.u(pos+4) && r.u(pos+8)==(2u|((length-4)<<16)));
    unsigned primary=r.b[pos+13],transfer=r.b[pos+14];
    dfd(r.b[pos+12]==model && primary<=1 && !r.b[pos+15]);
    dfd(t.srgb?transfer==2:transfer<=1);
    t.transfer=transfer==2?"sRGB":transfer?"LIN":"?";
    t.transfer+=primary?"/709":"/?";
    dfd(r.u(pos+16)==(t.block?0x303u:0u) &&
        r.u(pos+20)==(t.block?t.block:t.texel) && !r.u(pos+24));
    // Verify channel, signed/linear qualifiers, bit offset, range and sample position.
    for(unsigned i=0;i<samples;++i) {
        unsigned channel=i==3?15:i;
        if(t.kind==Kind::BGRA && i<3) channel=2-i;
        if(t.block) {
            if(model==128) channel=t.opaque?0:1;
            if(model==129 || model==130) channel=i?0:15;
        }
        if(model==133) channel|=128;
        if(t.sign) channel|=64;
        if(t.srgb && channel==15) channel|=16;
        unsigned bits=t.block?(model>=133?128:64):8;
        size_t s=pos+28+i*16;
        dfd(r.u(s)==((channel<<24)|((bits-1)<<16)|(i*bits)) && !r.u(s+4));
        if(model==133) {
            dfd(r.u(s+8)==(t.sign?0xbf800000u:0u) && r.u(s+12)==0x3f800000u);
            continue;
        }
        dfd(r.u(s+8)==(t.sign?(t.block?0x80000000u:0xffffff81u):0));
        dfd(r.u(s+12)==(t.sign?(t.block?0x7fffffffu:127u):(t.block?0xffffffffu:255u)));
    }
}
void metadata(TextureData& t,const Reader& r,size_t pos,size_t end) {
    std::string prev;
    unsigned count=0;
    bool writer=false;
    while(pos<end) {
        meta(++count<=128 && end-pos>=4);
        size_t n=r.u(pos);pos+=4;
        meta(n>=2 && n<=end-pos && n<=65536);
        auto s=reinterpret_cast<const char*>(r.b.data()+pos);
        auto sep=std::find(s,s+n,'\0');
        meta(sep>s && sep<s+n);
        std::string key(s,sep),value(sep+1,s+n);
        meta(key>prev);
        prev=key;
        if(key=="KTXorientation") {
            meta(value.size()==3 && !value[2] && (value[0]=='r'||value[0]=='l') &&
                 (value[1]=='d'||value[1]=='u'));
            t.flipX=value[0]=='l';t.flipY=value[1]=='u';
            meta(t.faces==1 || (!t.flipX && !t.flipY));
        } else if(key=="KTXswizzle") {
            meta(value==std::string("rgba",5));
        } else if(key=="KTXwriter") writer=true;
        else meta(key=="KTXwriterScParams" && writer);
        pos=r.align(pos+n,4);
        meta(pos<=end);
    }
}
#ifdef FACET_KTX_ZSTD
void inflateLevel(const uint8_t* src,size_t bytes,uint8_t* dst,size_t expected) {
    check(bytes>=4 && !std::memcmp(src,"\x28\xb5\x2f\xfd",4));
    auto size=ZSTD_getFrameContentSize(src,bytes);
    check((size==ZSTD_CONTENTSIZE_UNKNOWN || size==expected) && !ZSTD_getDictID_fromFrame(src,bytes));
    std::unique_ptr<ZSTD_DCtx,decltype(&ZSTD_freeDCtx)> ctx(ZSTD_createDCtx(),ZSTD_freeDCtx);
    check(ctx && !ZSTD_isError(ZSTD_DCtx_setParameter(ctx.get(),ZSTD_d_windowLogMax,26)),Issue::Limit);
    ZSTD_inBuffer in{src,bytes,0};
    ZSTD_outBuffer out{dst,expected,0};
    for(;;) {
        size_t before=in.pos,written=out.pos;
        size_t more=ZSTD_decompressStream(ctx.get(),&out,&in);
        check(!ZSTD_isError(more));
        if(!more) break;
        check(before!=in.pos || written!=out.pos);
    }
    check(in.pos==bytes && out.pos==expected);
}
#endif
}
Picture openKtx(Bytes bytes) {
    auto t=std::make_shared<TextureData>();
    Reader r{bytes};
    constexpr uint8_t magic[]={0xab,0x4b,0x54,0x58,0x20,0x32,0x30,0xbb,13,10,26,10};
    check(bytes.size()>=104 && !std::memcmp(bytes.data(),magic,12));
    unsigned w=r.u(20),h=r.u(24),levels=std::max(1u,r.u(40)),scheme=r.u(44);
    t->ktx=true;t->sourceBytes=bytes.size();t->zstd=scheme==2;
    t->faces=r.u(36);t->layers=std::max(1u,r.u(32));
    bool basis=!r.u(12);
    check(w && h && !r.u(28) && r.u(16)==1 && (!scheme || t->zstd || (basis && scheme==1)),Issue::Ktx);
    check(t->faces==1 || (t->faces==6 && w==h));
    check(bytes.size()<=budget && w<=8192 && h<=8192 && uint64_t(w)*h<=16777216 &&
          t->layers<=2048/t->faces && levels<=14,Issue::Limit);
    if(!basis) check(!r.wide(64) && !r.wide(72));
#ifndef FACET_BASIS
    if(basis) throw Failure(Issue::BasisOff);
#endif
#ifndef FACET_KTX_ZSTD
    check(!t->zstd,Issue::KtxZstd);
#endif
    size_t pos=80+24*levels;
    check(pos<=bytes.size() && r.u(48)==pos);
    dfd(r.u(52)<=bytes.size()-pos);
    if(!basis) descriptor(*t,r,r.u(12),pos,r.u(52));
    check(!t->block || r.u(40));
    pos+=r.u(52);
    auto length=r.u(60);
    meta(r.u(56)==(length?pos:0) && length<=bytes.size()-pos && length<=1048576 && !(length%4));
    metadata(*t,r,pos,pos+length);
    pos+=length;
#ifdef FACET_BASIS
    if(basis) {
        size_t total=basisDirectory(*t,r,pos,levels);
        t->file=runBasis(bytes,total);
        Picture source;
        source.data=std::move(t);
        return mip(source,0);
    }
#endif
    // Index in base-first order. Compute all byte counts before allocating output.
    size_t total=0;
    unsigned slices=t->layers*t->faces;
    for(unsigned i=0;i<levels;++i) {
        size_t slice=t->block?size_t((w+3)/4)*((h+3)/4)*t->block:size_t(w)*h*t->texel;
        check(slice<=(budget-total)/slices,Issue::Limit);
        check(r.wide(96+24*i)==slice*slices);
        t->levels.push_back({w,h,total,slice});
        total+=slice*slices;
        if(i+1<levels) check(w>1 || h>1);
        w=std::max(1u,w/2);h=std::max(1u,h/2);
    }
    // Stored smallest first. Enforcing exact offsets also excludes holes and aliases.
    for(unsigned j=levels;j>0;--j) {
        unsigned i=j-1;
        pos=r.align(pos,scheme?1:std::max(4u,t->block));
        auto n=r.wide(88+24*i);
        check(r.wide(80+24*i)==pos && n && n<=bytes.size()-pos);
        if(!scheme) {
            check(n==t->levels[i].slice*slices);
            t->levels[i].offset=pos;
        }
        pos+=size_t(n);
    }
    check(pos==bytes.size());
    if(!scheme) t->file=std::move(bytes);
#ifdef FACET_KTX_ZSTD
    else {
        t->file.resize(total);
        for(unsigned i=0;i<levels;++i) {
            auto& l=t->levels[i];
            inflateLevel(bytes.data()+size_t(r.wide(80+24*i)),size_t(r.wide(88+24*i)),
                         t->file.data()+l.offset,l.slice*slices);
        }
    }
#endif
    if(t->kind==Kind::BC6) for(auto l:t->levels)
        for(size_t i=0;i<l.slice*slices;i+=16) check(validBC6(t->file[l.offset+i]));
    if(t->kind==Kind::BC7) for(auto l:t->levels)
        for(size_t i=0;i<l.slice*slices;i+=16) check(t->file[l.offset+i]!=0);
    Picture source;
    source.data=std::move(t);
    return mip(source,0);
}
}
