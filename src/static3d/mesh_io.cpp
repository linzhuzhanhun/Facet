#include "text.h"
#include <cstring>
#include <limits>
#include <string>

namespace static3d {
namespace {
using Word=std::string_view;
void expect(Reader& r,std::initializer_list<Word> words) {
    r.require();
    if(r.words.size()!=words.size() || !std::equal(words.begin(),words.end(),r.words.begin()))
        r.fail(Problem::Layout);
}
uint64_t little(Reader& r,int bytes) {
    unsigned char b[8];
    if(!r.in.read(reinterpret_cast<char*>(b),bytes))throw Error(Problem::Data,0);
    uint64_t v=0;
    for(int i=bytes-1;i>=0;i--)v=v*256+b[i];
    return v;
}
template<class T,class U> double real(U bits) {
    static_assert(sizeof(T)==sizeof(U) && std::numeric_limits<T>::is_iec559);
    T x;
    std::memcpy(&x,&bits,sizeof x);
    if(!std::isfinite(x))throw Error(Problem::Data,0);
    return x;
}
void face(Data& d,unsigned* ids,unsigned n,size_t& budget,int line) {
    if(n<3 || n>128)throw Error(Problem::Polygon,line);
    if(d.triangles.size()+n-2>maxTriangles || (budget+=n*n)>50000000)
        throw Error(Problem::Limit,line);
    polygon(d,ids,n,budget,line);
    ++d.faces;
}
struct Scalar {
    int width;
    bool sign,fp;
    double read(Reader& r,bool binary,size_t col) const {
        if(fp) {
            if(binary)return width==4?real<float>(uint32_t(little(r,4))):real<double>(little(r,8));
            return width==4?double(r.number<float>(col)):r.number<double>(col);
        }
        int64_t range=int64_t(1)<<(width*8);
        if(binary) {
            int64_t x=int64_t(little(r,width));
            return sign && x>=range/2?x-range:x;
        }
        auto x=r.number<int64_t>(col);
        if(sign?(x< -range/2 || x>=range/2):(x<0 || x>=range))r.fail();
        return double(x);
    }
};
Scalar type(Reader& r,Word t) {
    if(t=="float" || t=="float32")return {4,true,true};
    if(t=="double" || t=="float64")return {8,true,true};
    bool sign=t.front()!='u';
    if(!sign)t.remove_prefix(1);
    if(t=="char" || t=="int8")return {1,sign,false};
    if(t=="short" || t=="int16")return {2,sign,false};
    if(t=="int" || t=="int32")return {4,sign,false};
    r.fail(Problem::Unsupported);
}
}
Data stl(std::istream& in) {
    Reader r(in);
    Data d;
    in.seekg(0,std::ios::end);
    auto bytes=in.tellg();
    if(bytes<0 || bytes>128*1024*1024)r.fail(Problem::Limit);
    size_t budget=0;
    // Binary headers are arbitrary, including the prefix "solid".
    uint64_t count=0;
    if(bytes>=84) {
        in.seekg(80);count=little(r,4);
    }
    bool binary=uint64_t(bytes)==84+50*count;
    if(binary) {
        if(!count || count>maxPoints/3)r.fail(Problem::Limit);
        d.format="STL LE";
        d.vertices.reserve(count*3);d.triangles.reserve(count);
    } else {
        d.format="STL ASCII";
        in.seekg(0);
        r.require();
        if(r.words[0]!="solid")r.fail(Problem::Layout);
    }
    while(binary?d.faces<count:true) {
        if(binary) {
            for(int i=0;i<3;i++)real<float>(uint32_t(little(r,4)));
        } else {
            r.require();
            if(r.words[0]=="endsolid")break;
            if(r.words.size()!=5 || r.words[0]!="facet" || r.words[1]!="normal")r.fail(Problem::Layout);
            for(int i=2;i<5;i++)r.number<double>(i);
            expect(r,{"outer","loop"});
        }
        unsigned ids[3];
        for(auto& id:ids) {
            Vertex v{};
            if(!binary) {
                r.require();
                if(r.words.size()!=4 || r.words[0]!="vertex")r.fail(Problem::Layout);
            }
            for(int j=0;j<3;j++)v.p[j]=binary?real<float>(uint32_t(little(r,4))):r.number<double>(j+1);
            id=unsigned(d.vertices.size());d.add(v,r.line);
        }
        if(binary) {
            if(little(r,2))d.format="STL LE *";
        } else {
            expect(r,{"endloop"});expect(r,{"endfacet"});
        }
        face(d,ids,3,budget,r.line);
    }
    if(!d.faces || (!binary && r.next()))r.fail();
    return d;
}
Data ply(std::istream& in) {
    Reader r(in);
    Data d;
    expect(r,{"ply"});
    r.require();
    auto& w=r.words;
    if(w.size()!=3 || w[0]!="format" || w[2]!="1.0")r.fail(Problem::Layout);
    bool binary=w[1]=="binary_little_endian";
    if(!binary && w[1]!="ascii")r.fail(Problem::Unsupported);
    d.format=binary?"PLY LE":"PLY ASCII";
    struct Field {std::string name; Scalar scalar;int slot;};
    std::vector<Field> fields;
    constexpr Word names[]={"x","y","z","red","green","blue","alpha"};
    unsigned vertices=0,faces=0,mask=0;
    bool faceElement=false,indices=false;
    Scalar length{},index{};
    while(true) {
        r.require();
        if(r.bytes>65536)r.fail(Problem::Limit);
        if(w[0]=="comment" || w[0]=="obj_info")continue;
        if(w[0]=="end_header" && w.size()==1)break;
        if(w[0]=="element" && w.size()==3) {
            if(w[1]=="vertex" && !vertices) {
                vertices=r.number<unsigned>(2);
                if(!vertices || vertices>maxPoints)r.fail(Problem::Limit);
            } else if(w[1]=="face" && vertices && !faceElement) {
                faceElement=true;faces=r.number<unsigned>(2);
                if(faces>maxTriangles)r.fail(Problem::Limit);
            } else r.fail(Problem::Unsupported);
        } else if(w[0]=="property" && vertices && !faceElement && w.size()==3) {
            if(fields.size()>=32 || w[2].size()>64)r.fail(Problem::Limit);
            for(auto& f:fields)if(f.name==w[2])r.fail(Problem::Layout);
            auto scalar=type(r,w[1]);
            int slot=0;while(slot<7 && names[slot]!=w[2])++slot;
            if(slot>=3 && slot<7 && (scalar.width!=1 || scalar.sign))r.fail(Problem::Color);
            mask|=1u<<slot;
            fields.push_back({std::string(w[2]),scalar,slot});
        } else if(faceElement && !indices && w.size()==5 && w[0]=="property" && w[1]=="list" &&
                  (w[4]=="vertex_indices" || w[4]=="vertex_index")) {
            length=type(r,w[2]);index=type(r,w[3]);
            if(length.fp || index.fp)r.fail(Problem::Layout);
            indices=true;
        } else r.fail(Problem::Unsupported);
    }
    if((mask&7)!=7 || faceElement!=indices)r.fail(Problem::Layout);
    d.colored=(mask&56)==56;
    if((mask&120) && !d.colored)r.fail(Problem::Color);
    if(binary)r.line=0;
    for(unsigned i=0;i<vertices;i++) {
        if(!binary){r.require();if(w.size()!=fields.size())r.fail(Problem::Layout);}
        Vertex v{};
        for(size_t j=0;j<fields.size();j++) {
            int slot=fields[j].slot;
            double x=fields[j].scalar.read(r,binary,j);
            if(slot<3)v.p[slot]=x;
            else if(slot<7)v.color[slot-3]=static_cast<unsigned char>(x);
        }
        d.add(v,r.line);
    }
    size_t budget=0;
    for(unsigned i=0;i<faces;i++) {
        if(!binary)r.require();
        auto size=length.read(r,binary,0);
        if(size<3 || size>128)r.fail(Problem::Polygon);
        unsigned ids[128],n=unsigned(size);
        if(!binary && w.size()!=n+1)r.fail(Problem::Layout);
        for(unsigned j=0;j<n;j++) {
            double k=index.read(r,binary,j+1);
            if(k<0 || k>=vertices)r.fail(Problem::Index);
            ids[j]=unsigned(k);
        }
        face(d,ids,n,budget,r.line);
    }
    if(binary?(in.peek()!=EOF || in.bad()):r.next())r.fail(Problem::Layout);
    return d;
}
}
