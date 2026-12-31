#include "image.h"
#include <fstream>
#include <iostream>
#include <algorithm>
using namespace raster;
static Bytes readFile(std::string path) {
    std::ifstream f(path,std::ios::binary);
    if(!f) throw std::runtime_error(path);
    return {std::istreambuf_iterator<char>(f),{}};
}
static unsigned word(const Bytes& b,size_t pos) {
    unsigned v=0;
    for(unsigned i=0;i<4;++i) v|=unsigned(b.at(pos+i))<<(8*i);
    return v;
}
#define REQUIRE(x) if(!(x)) throw std::runtime_error(#x)
static void verify(std::string name,unsigned layers,unsigned faces,bool alpha) {
    std::cerr<<name<<std::endl;
    auto p=openKtx(readFile(name+".ktx2"));
    auto ref=readFile(name+".ref");
    REQUIRE(p.layers==layers && p.faces==faces && p.levels==(faces==6?1u:4u));
    REQUIRE(word(ref,12)==(name=="ea"?37u:43u));
    REQUIRE(p.layout.find(name=="ea"?"LIN":"sRGB")!=std::string::npos);
    for(unsigned i=0;i<p.levels;++i) for(unsigned j=0;j<layers*faces;++j) {
        auto q=surface(p,i,j/faces,j%faces);
        unsigned n=8>>i,off=word(ref,80+24*i)+4*n*n*j;
        REQUIRE(q.width==n && q.height==n && q.transcoded && q.alpha==alpha);
        for(unsigned y=0;y<n;++y) for(unsigned x=0;x<n;++x)
            for(unsigned c=0;c<4;++c)
                REQUIRE(q.at(x,y)[c]==ref.at(off+4*((name=="orient"?n-1-y:y)*n+x)+c));
    }
}
static Issue reject(Bytes b) {
    try {openKtx(std::move(b));}
    catch(const Failure& e) {return e.reason;}
    throw std::runtime_error("invalid Basis accepted");
}
int main() {
    verify("etc",1,1,true);verify("ea",2,1,false);
    verify("uc",1,6,false);verify("orient",1,1,true);
    auto z=readFile("uz.ktx2");
#ifdef FACET_KTX_ZSTD
    verify("uz",1,1,true);
    z.at(word(z,80))=0;reject(z);
#else
    REQUIRE(reject(z)==Issue::KtxZstd);
#endif
    auto b=readFile("etc.ktx2");
    unsigned s=word(b,64),d=word(b,48);
    for(unsigned off:{21u,33u,44u,64u,72u,80u,95u,96u,d+12,d+15,d+47,s+4,s+20,s+32}) {
        auto bad=b;bad.at(off)^=255;reject(bad);
    }
    auto shortFile=b;shortFile.pop_back();reject(shortFile);
    unsigned start=s+20+20*word(b,40),end=s+word(b,72);
    std::fill(b.begin()+start,b.begin()+end,0);
    std::ofstream("corrupt.ktx2",std::ios::binary).write((char*)b.data(),b.size());
    REQUIRE(reject(b)==Issue::BasisFailed);
}
