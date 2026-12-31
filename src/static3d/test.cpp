#include "data.h"
#include <fstream>
#include <sstream>
#include <string>
using namespace static3d;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (0)
using Parser=Data(*)(std::istream&);
Data coordinates(std::istream& in) {return xyz(in);}
Data read(Parser parse,const std::string& s) {std::istringstream in(s); return parse(in);}
void reject(Parser parse,const std::string& s,Problem expected) {
    try { read(parse,s); }
    catch(const Error& e) {CHECK(e.reason==expected && e.line>0); return;}
    throw std::runtime_error("accepted malformed input");
}
int main(int argc,char** argv) {
    if(argc==2) {
        for(auto ext:{"stl","ply"}) {
            Data text,binary;
            bool colored=std::string(ext)=="ply";
            for(auto name:{"text","little"}) {
                std::ifstream file(std::string(argv[1])+"/"+name+"."+ext,std::ios::binary);
                auto& m=std::string(name)=="text"?text:binary;
                m=colored?ply(file):stl(file);
                CHECK(m.triangles.size()==12 && m.faces==(colored?6:12));
                CHECK(m.low==Vec({-1,-2,-3}) && m.high==Vec({1,2,3}));
                CHECK(m.colored==colored);
                if(colored)for(auto& v:m.vertices)CHECK(v.color[0]>=254 && !v.color[1] && !v.color[2]);
            }
            CHECK(text.triangles==binary.triangles && text.vertices.size()==binary.vertices.size());
            for(size_t i=0;i<text.vertices.size();i++)CHECK(text.vertices[i].p==binary.vertices[i].p);
        }
    }
    std::string triangle="solid s\nfacet normal 0 0 1\nouter loop\nvertex -1 0 0\nvertex 1 0 0\nvertex 0 1e0 0\nendloop\nendfacet\nendsolid s";
    CHECK(read(stl,triangle).faces==1);
    reject(stl,triangle.substr(0,triangle.find("endsolid")),Problem::Data);
    reject(stl,triangle+"\nextra",Problem::Data);
    auto malformed=[](Parser parse,std::string data){
        try {read(parse,data);}catch(const Error&){return;}
        throw std::runtime_error("accepted corrupt mesh");
    };
    std::string bytes="solid header";
    bytes.resize(134);bytes[80]=1;
    bytes[110]=bytes[126]=char(128);bytes[111]=bytes[127]=63;
    CHECK(read(stl,bytes).triangles.size()==1);
    malformed(stl,bytes.substr(0,133));malformed(stl,bytes+"x");
    bytes[111]=char(255);malformed(stl,bytes);
    std::string props="property float z\nproperty double x\nproperty short y\n";
    auto plyHeader="ply\nformat ascii 1.0\nelement vertex 5\n"+props+
        "element face 1\nproperty list uchar int vertex_indices\nend_header\n0 0 0\n0 2 0\n0 2 2\n0 1 1\n0 0 2\n";
    CHECK(read(ply,plyHeader+"5 0 1 2 3 4").triangles.size()==3);
    reject(ply,plyHeader+"3 0 1 5",Problem::Index);
    reject(ply,plyHeader+"3 0 1 -1",Problem::Index);
    malformed(ply,plyHeader+"3 0 1");
    malformed(ply,"ply\nformat ascii 1.0\nelement vertex 1000001\n");
    auto cloudHeader="ply\nformat binary_little_endian 1.0\nelement vertex 1\n"+props+
        "property uchar blue\nproperty uchar red\nproperty uchar green\nend_header\n";
    std::string record(14,0);record[12]=char(254);record[13]=char(255);record+="ABC";
    auto point=read(ply,cloudHeader+record);
    CHECK(point.triangles.empty() && point.vertices[0].p[1]==-2 && point.vertices[0].color[0]=='B');
    malformed(ply,cloudHeader+record.substr(1));malformed(ply,cloudHeader+record+"!");
    malformed(ply,"ply\nformat binary_big_endian 1.0\n");
    std::ifstream a("pyramid.off"),b("palette.coff"),c("axes.xyz"),d("points.pcd");
    auto mesh=off(a),palette=off(b),axes=xyz(c),cloud=pcd(d);
    CHECK(mesh.triangles.size()==6 && mesh.faces==5 && mesh.high[1]==1.8);
    CHECK(palette.colored && palette.triangles.size()==2 && palette.vertices[1].color[1]==255);
    CHECK(axes.vertices.size()==10 && axes.high[2]==3 && axes.vertices[9].color[2]==255);
    CHECK(cloud.vertices[0].color[0]==255 && cloud.vertices[2].color[2]==255);
    auto one=read(off,"COFF\n1 0 0\n1 2 3 0.5 1 0 0.25");
    CHECK(one.vertices[0].color[0]==128 && one.vertices[0].color[3]==64);
    auto mixed=read(off,"COFF 2 0 0\n1 2 3 1 0 0\n0 0 0 0.5 1 0");
    CHECK(mixed.vertices[0].color[0]==255 && mixed.vertices[1].color[0]==128);
    reject(off,"COFF 2 0 0\n1 2 3 255 0 0\n0 0 0 0.5 1 0",Problem::Color);
    std::string base="OFF\n5 1 0\n0 0 0\n2 0 0\n2 2 0\n1 1 0\n0 2 0\n";
    auto checkArea=[](const Data& d,double area) {
        double sum=0;
        for (auto tri:d.triangles) {
            auto a=d.vertices[tri[0]].p,b=d.vertices[tri[1]].p,c=d.vertices[tri[2]].p;
            double t=((b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]))/2;
            CHECK(t*area>0);
            sum+=t;
        }
        CHECK(sum==area);
    };
    checkArea(read(off,base+"5 0 1 2 3 4"),3);
    checkArea(read(off,base+"5 4 3 2 1 0"),-3);
    std::ifstream notch("notch.off");
    auto concave=off(notch);
    CHECK(concave.triangles.size()==6);
    checkArea(concave,10);
    reject(off,base+"5 0 2 4 1 3",Problem::Polygon);
    reject(off,"OFF 5 1 0\n0 0 0\n2 0 0\n3 2 0\n1 3 0\n-1 2 0\n5 0 2 4 1 3",Problem::Polygon);
    reject(off,"OFF 4 1 0\n0 0 0\n1 0 0\n2 0 0\n0 1 0\n4 0 1 2 3",Problem::Polygon);
    reject(off,base+"4 0 2 1 4",Problem::Polygon);
    reject(off,base+"3 0 0 1",Problem::Polygon);
    reject(off,base+"3 0 1 5",Problem::Index);
    reject(off,base+"3 0 1 -1",Problem::Index);
    reject(off,base+"3 0 1",Problem::Layout);
    reject(off,"OFF 1000001 0 0",Problem::Limit);
    reject(off,"OFF 2 0 0\n0 0 0",Problem::Data);
    reject(off,"COFF 1 0 0\n0 0 0 255 100 256",Problem::Color);
    reject(off,"OFF 4 1 0\n0 0 0\n1 0 0\n1 1 0\n0 1 1\n4 0 1 2 3",Problem::Polygon);
    auto pts=read(coordinates,"\xef\xbb\xbf# comment\r\n-3\t+2 1e-3 # meters\n2 -1 0");
    CHECK(pts.low[0]==-3 && pts.high[2]==.001 && !pts.colored);
    std::istringstream rgb("0 0 0 20 40 200");
    CHECK(xyz(rgb,true).vertices[0].color[2]==200);
    reject(coordinates,"0 0 0 1 0 0",Problem::XyzLayout);
    reject(coordinates,"X Y Z\n0 1 0\n1 2 3 4",Problem::XyzLayout);
    reject(coordinates,"0 nan 1",Problem::Data);
    reject(coordinates,"0 1 1e13",Problem::Data);
    reject(coordinates,std::string(9000,'0'),Problem::Limit);
    std::string header="VERSION 0.7\nFIELDS x y z rgba\nSIZE 4 4 4 4\nTYPE F F F U\nWIDTH 1\nHEIGHT 1\nPOINTS 1\nDATA ";
    auto binary=header+"binary\n"+std::string("\0\0\x80\x3f\0\0\0\xc0\0\0\0\0\x33\x22\x11\xff",16);
    auto pc=read(pcd,binary);
    CHECK(pc.low[0]==1 && pc.high[1]==-2 && pc.vertices[0].color==Color8({17,34,51,255}));
    reject(pcd,binary.substr(0,binary.size()-1),Problem::Data);
    reject(pcd,binary+"x",Problem::Layout);
    // A 32-bit product would wrap to one, matching the declared point count.
    auto oversized=binary;
    oversized.replace(oversized.find("WIDTH"),sizeof("WIDTH 1\nHEIGHT 1")-1,
                      "WIDTH 4294967295\nHEIGHT 4294967295");
    reject(pcd,oversized,Problem::Limit);
    auto crlf=header+"binary\r\n"+binary.substr(binary.size()-16,12)+std::string("\x1a\x0d\x0a\xff",4);
    CHECK(read(pcd,crlf).vertices[0].color==Color8({10,13,26,255}));
    auto packed=header+"binary_compressed\n";
    auto block=[&](std::string src,unsigned len=16){
        return packed+char(src.size())+std::string(3,0)+char(len)+std::string(3,0)+src;
    };
    auto zeros=read(pcd,block(std::string("\0\0\xe0\x06\0",5)));
    CHECK(zeros.vertices[0].color[3]==0);
    reject(pcd,packed,Problem::Data);
    reject(pcd,block("x",15),Problem::Limit);
    reject(pcd,block(std::string(33,'x')),Problem::Limit);
    reject(pcd,block(std::string("\x20\0",2)),Problem::Data);
    reject(pcd,block(std::string("\0\0\xe0\x07\0",5)),Problem::Data);
    reject(pcd,block(std::string("\0\0\xe0",3)),Problem::Data);
    reject(pcd,block(std::string("\x08\0",2)),Problem::Data);
    reject(pcd,block(std::string("\0\0",2)),Problem::Data);
    // Three primary-color points encoded independently with liblzf.
    auto three=header;
    three.replace(three.find("WIDTH 1"),7,"WIDTH 3");
    three.replace(three.find("POINTS 1"),8,"POINTS 3");
    auto points=read(pcd,three+"binary_compressed\n"+
        std::string("\x17\0\0\0\x30\0\0\0\x04\0\0\x80\xbf\0\x60\0\x01\x80\x3f\x60\x06\xe0\x0c\0\0\xff\xa0\x02\x01\0\0",31));
    for (int i=0;i<3;++i) {
        CHECK(points.vertices[i].p==cloud.vertices[i].p);
        CHECK(points.vertices[i].color[i]==255);
    }
    reject(pcd,header+"ascii\n0 0 nan 123",Problem::Data);
    header.replace(header.find("WIDTH 1"),7,"WIDTH 2");
    reject(pcd,header+"ascii",Problem::Limit);
}
