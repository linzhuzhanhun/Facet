#include "text.h"
#include <cstring>

namespace static3d {
namespace {
uint32_t little(const unsigned char* b) {
    return b[0]|(uint32_t(b[1])<<8)|(uint32_t(b[2])<<16)|(uint32_t(b[3])<<24);
}
// PCL binary_compressed stores whole field planes. Bound both sizes before
// allocating and decode references forward, including overlapping copies.
std::vector<unsigned char> planes(Reader& r,size_t bytes) {
    unsigned char prefix[8];
    if (!r.in.read(reinterpret_cast<char*>(prefix),8)) r.fail();
    size_t size=little(prefix);
    if (!size || size>2*bytes || little(prefix+4)!=bytes) r.fail(Problem::Limit);
    std::vector<unsigned char> src(size),dst(bytes);
    if (!r.in.read(reinterpret_cast<char*>(src.data()),size)) r.fail();
    size_t i=0,o=0;
    auto byte=[&]()->size_t {
        if (i>=size) r.fail();
        return src[i++];
    };
    while (i<size) {
        size_t tag=byte();
        if (tag<32) {
            size_t n=tag+1;
            if (n>size-i || n>bytes-o) r.fail();
            std::memcpy(dst.data()+o,src.data()+i,n);
            i+=n;
            o+=n;
        } else {
            size_t n=tag>>5;
            if (n==7) n+=byte();
            n+=2;
            size_t distance=1+((tag&31)<<8)+byte();
            if (distance>o || n>bytes-o) r.fail();
            for (size_t k=0;k<n;++k,++o) dst[o]=dst[o-distance];
        }
    }
    if (o!=bytes) r.fail();
    return dst;
}
}
// Narrow PCD 0.7 profile. Reject unrecognized fields and layouts before reading data.
Data pcd(std::istream& in) {
    static_assert(sizeof(float)==4);
    Reader r(in);
    auto& w=r.words;
    auto header=[&](std::string_view key,size_t count){
        r.require();
        if (w[0]!=key || w.size()!=count+1) r.fail(Problem::Layout);
    };
    header("VERSION",1);
    if (w[1]!=".7" && w[1]!="0.7") r.fail(Problem::Unsupported);
    r.require();
    if ((w.size()!=4 && w.size()!=5) || w[0]!="FIELDS" || w[1]!="x" || w[2]!="y" || w[3]!="z")
        r.fail(Problem::Layout);
    Data d;
    d.format="PCD";
    d.colored=w.size()==5;
    bool rgba=d.colored && w[4]=="rgba";
    if (d.colored && !rgba && w[4]!="rgb") r.fail(Problem::Unsupported);
    size_t fields=w.size()-1;
    header("SIZE",fields);
    for (size_t i=1;i<=fields;++i) if (w[i]!="4") r.fail(Problem::Unsupported);
    header("TYPE",fields);
    for (int i=1;i<=3;++i) if (w[i]!="F") r.fail(Problem::Unsupported);
    bool packedFloat=d.colored && w[4]=="F";
    if (d.colored && !packedFloat && w[4]!="U") r.fail(Problem::Unsupported);
    r.require();
    if (w[0]=="COUNT") {
        if (w.size()!=fields+1) r.fail(Problem::Layout);
        for (size_t i=1;i<=fields;++i) if (w[i]!="1") r.fail(Problem::Unsupported);
        r.require();
    }
    if (w[0]!="WIDTH" || w.size()!=2) r.fail(Problem::Layout);
    auto width=r.number<unsigned>(1);
    header("HEIGHT",1);
    auto height=r.number<unsigned>(1);
    r.require();
    if (w[0]=="VIEWPOINT") {
        if (w.size()!=8) r.fail(Problem::Layout);
        for (int i=1;i<=7;++i) r.number<double>(i);
        r.require();
    }
    if (w[0]!="POINTS" || w.size()!=2) r.fail(Problem::Layout);
    unsigned count=r.number<unsigned>(1);
    if (!count || count>maxPoints || uint64_t(width)*height!=count) r.fail(Problem::Limit);
    header("DATA",1);
    bool compressed=w[1]=="binary_compressed";
    bool binary=compressed || w[1]=="binary";
    if (!binary && w[1]!="ascii") r.fail(Problem::Unsupported);
    std::vector<unsigned char> raw;
    if (compressed) raw=planes(r,4*fields*count);
    d.vertices.reserve(count);
    for (unsigned i=0;i<count;++i) {
        Vertex v{};
        uint32_t bits=0;
        if (binary) {
            unsigned char row[16];
            if (!compressed && !in.read(reinterpret_cast<char*>(row),4*fields)) r.fail();
            for (size_t k=0;k<fields;++k) {
                bits=little(compressed?raw.data()+4*(k*count+i):row+4*k);
                if (k<3) {
                    float x;
                    std::memcpy(&x,&bits,4);
                    v.p[k]=x;
                }
            }
        } else {
            r.require();
            if (w.size()!=fields) r.fail(Problem::Layout);
            for (int k=0;k<3;++k) v.p[k]=r.number<float>(k);
            if (packedFloat) {
                float f=r.number<float>(3);
                std::memcpy(&bits,&f,4);
            } else if (d.colored) bits=r.number<uint32_t>(3);
        }
        if (d.colored) v.color={uint8_t(bits>>16),uint8_t(bits>>8),uint8_t(bits),uint8_t(rgba?bits>>24:255)};
        d.add(v,r.line);
    }
    if (binary) {
        if (in.peek()!=std::char_traits<char>::eof() || in.bad()) r.fail(Problem::Layout);
    } else if (r.next()) r.fail(Problem::Layout);
    return d;
}
}
