#include "model.h"
#include "../static3d/text.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

namespace obj {
namespace {
namespace fs=std::filesystem;
using static3d::Reader;
using Word=std::string_view;
struct Material {
    RGBA diffuse{1,1,1,1};
    int base=-1,normal=-1;
    bool dissolve=false;
};
struct Position {Point p; RGBA color; bool colored;};
struct Ref {int v,t,n;};
struct Parser {
    Model out;
    Scene& s=out.scene;
    fs::path root;
    std::vector<Position> positions;
    // At most three boundary entries per output triangle. Ignore UV/normal seams.
    std::vector<std::pair<int,int>> boundaries;
    std::vector<Point> uv,normals;
    std::map<std::string,Material> materials;
    std::set<std::string> libraries;
    size_t work=0,total=0;
    Part current;
    bool dirty=true,mtl=false;
    int line=0;
    void check(bool ok,Problem why=Problem::Syntax) const {
        if(!ok) throw Failure(why,line,mtl);
    }
    std::string name(const Reader& r) const {
        check(r.words.size()>1);
        auto first=r.words[1],last=r.words.back();
        std::string v(first.data(),last.data()+last.size());
        check(v.size()<=512,Problem::Limit);
        for(unsigned char c:v) check(c>=32 && c!=127);
        return v;
    }
    fs::path local(fs::path dir,std::string value) const {
        std::replace(value.begin(),value.end(),'\\','/');
        check(!value.empty() && value[0]!='/' && value.find(':')==value.npos,Problem::Unsafe);
        auto rel=fs::u8path(value);
        check(!rel.has_root_path() && rel.has_filename(),Problem::Unsafe);
        for(auto& part:rel) {
            if(part==".") continue;
            auto token=part.u8string();
            check(!token.empty() && token.back()!='.' && token.back()!=' ',Problem::Unsafe);
            dir/=part;
            check(!fs::is_symlink(fs::symlink_status(root/dir)),Problem::Unsafe);
        }
        return dir;
    }
    float unit(const Reader& r,int i) const {
        auto v=r.number<double>(i);check(v>=0 && v<=1);return float(v);
    }
    void library(const fs::path& path) {
        if(!libraries.insert(path.generic_u8string()).second) return;
        check(libraries.size()<=16,Problem::Limit);
        if(!fs::exists(root/path)) {out.missing=true;return;}
        check(fs::is_regular_file(root/path),Problem::Unsafe);
        total+=fs::file_size(root/path);
        check(total<=8u<<20,Problem::Limit);
        std::ifstream in(root/path,std::ios::binary);
        check(bool(in));
        Reader r(in);
        Material* mat=nullptr;
        std::string label;
        mtl=true;
        while(r.next()) {
            line=r.line;
            auto key=r.words[0];
            if(key=="newmtl") {
                label=name(r);
                check(materials.size()<4096,Problem::Limit);
                auto result=materials.emplace(label,Material{});
                check(result.second);
                mat=&result.first->second;
                continue;
            }
            check(mat!=nullptr);
            if(key=="Kd") {
                check(r.words.size()==4);
                mat->diffuse={unit(r,1),unit(r,2),unit(r,3),mat->diffuse.a};
            } else if(key=="d" || key=="Tr") {
                check(r.words.size()==2 && !mat->dissolve);
                mat->dissolve=true;
                mat->diffuse.a=key=="d"?unit(r,1):1-unit(r,1);
                out.opacity|=mat->diffuse.a<1;
            } else if(key=="norm" || key=="bump" || key=="disp" || key=="refl" ||
                      key.substr(0,4)=="map_") {
                auto value=name(r);
                if(value.front()=='-') {out.ignored=true;continue;}
                auto rel=local(path.parent_path(),value);
                if(key!="map_Kd" && key!="norm") {out.ignored=true;continue;}
                int& slot=key=="norm"?mat->normal:mat->base;
                check(slot<0);
                check(s.textures.size()<64,Problem::Limit);
                slot=int(s.textures.size());
                TextureInfo info;
                info.path=rel.generic_u8string();
                info.role=key=="norm"?"Normal":"Base";
                info.bindings=label+"  "+std::string(key);
                s.textures.push_back(std::move(info));
            } else if(key!="Ka" && key!="Ks" && key!="Ns" && key!="Ni" && key!="illum" && key!="Ke")
                out.ignored=true;
        }
        mtl=false;
    }
    int index(Word w,size_t count) const {
        int n=0;
        if(!w.empty() && w.front()=='+') {w.remove_prefix(1);check(!w.empty() && w.front()!='-');}
        auto last=w.data()+w.size();
        auto parsed=std::from_chars(w.data(),last,n);
        check(parsed.ec==std::errc{} && parsed.ptr==last && n && n>=-int(count) && n<=int(count));
        return n>0?n-1:int(count)+n;
    }
    Ref ref(Word w) const {
        auto a=w.find('/');
        Ref v{index(w.substr(0,a),positions.size()),-1,-1};
        if(a!=w.npos) {
            w.remove_prefix(a+1);
            auto b=w.find('/');
            if(b!=0) v.t=index(w.substr(0,b),uv.size());
            if(b!=w.npos) v.n=index(w.substr(b+1),normals.size());
        }
        return v;
    }
    void face(const Reader& r) {
        unsigned n=unsigned(r.words.size()-1);
        check(n>=3);
        check(n<=128 && (work+=n*n)<=50000000 && s.surfaces.size()+n-2<=300000,Problem::Limit);
        if(dirty) {
            check(out.parts.size()<16384,Problem::Limit);
            out.parts.push_back(current);
            s.hierarchy.push_back(current.object+" "+current.group+" "+current.material);
            dirty=false;
        }
        static3d::Data polygon;
        Ref refs[128];
        unsigned ids[128];
        bool color=true;
        for(unsigned i=0;i<n;i++) {
            auto v=refs[i]=ref(r.words[i+1]);
            check((v.t<0)==(refs[0].t<0) && (v.n<0)==(refs[0].n<0));
            ids[i]=i;
            auto& pos=positions[v.v];
            color&=pos.colored;
            polygon.add({{pos.p.x,pos.p.y,pos.p.z}},line);
        }
        static3d::polygon(polygon,ids,n,work,line);
        for(unsigned i=0;i<n;i++)
            boundaries.push_back(std::minmax(refs[i].v,refs[(i+1)%n].v));
        out.part.push_back(unsigned(out.parts.size()-1));
        ++s.faces;
        if(refs[0].t>=0) s.uvFaces.push_back(s.faces);
        for(auto tri:polygon.triangles) {
            Surface surface;
            surface.faceId=s.faces;
            surface.colors=color;
            surface.uv=refs[0].t>=0;
            s.surfaces.push_back(surface);
            for(auto j:tri) {
                auto v=refs[j];
                s.corners.push_back(positions[v.v].p);
                Attribute attr;
                if(v.t>=0) {attr.u=float(uv[v.t].x);attr.v=float(1-uv[v.t].y);}
                attr.color=positions[v.v].color;
                s.attributes.push_back(attr);
                out.normals.push_back(v.n>=0?normals[v.n]:Point{});
            }
        }
    }
    Model read(const fs::path& path) {
        root=path.parent_path();
        check(fs::is_regular_file(path));
        check(fs::file_size(path)<=64u<<20,Problem::Limit);
        std::ifstream in(path,std::ios::binary);
        check(bool(in));
        Reader r(in);
        while(r.next()) {
            line=r.line;
            auto key=r.words[0];
            auto count=r.words.size();
            if(key=="v" || key=="vn" || key=="vt") {
                check(positions.size()+uv.size()+normals.size()<1500000,Problem::Limit);
                check(key=="v"?(count==4 || count==5 || count==7):key=="vt"?(count==3 || count==4):count==4);
                Point p{r.number<double>(1),r.number<double>(2),count>3?r.number<double>(3):0};
                check(std::max({std::abs(p.x),std::abs(p.y),std::abs(p.z)})<=1e12);
                if(key=="v") {
                    if(count==5) check(r.number<double>(4)==1,Problem::Unsupported);
                    Position pos{p,{},count==7};
                    if(pos.colored) {pos.color={unit(r,4),unit(r,5),unit(r,6),1};s.colorSets=1;}
                    positions.push_back(pos);
                } else if(key=="vt") {check(p.z==0,Problem::Unsupported);uv.push_back(p);}
                else {
                    double len=std::hypot(p.x,p.y,p.z);check(len>0);
                    normals.push_back({p.x/len,p.y/len,p.z/len});
                }
            } else if(key=="f") face(r);
            else if(key=="mtllib") library(local({},name(r)));
            else if(key=="o" || key=="g" || key=="usemtl") {
                auto& dst=key=="o"?current.object:key=="g"?current.group:current.material;
                dst=count==1 && key=="g"?"":name(r);
                dirty=true;
            } else if(key!="s") check(false,Problem::Unsupported);
        }
        check(!s.corners.empty());
        for(auto& f:s.surfaces) {
            auto& label=out.parts[out.part[f.faceId-1]].material;
            auto it=materials.find(label);
            int normal=-1;
            if(it==materials.end()) out.missing|=!label.empty();
            else {
                auto& m=it->second;
                f.base=m.diffuse;f.texture=m.base;normal=m.normal;
                out.noUV|=!f.uv && (m.base>=0 || normal>=0);
            }
            out.normalMap.push_back(normal);
        }
        std::sort(boundaries.begin(),boundaries.end());
        s.edges=std::unique(boundaries.begin(),boundaries.end())-boundaries.begin();
        s.up="?";s.vertices=positions.size();s.materials=materials.size();
        s.triangles=s.surfaces.size();s.uvSets=!s.uvFaces.empty();
        return std::move(out);
    }
};
}
Model load(const std::string& file) {
    Parser p;
    try {return p.read(fs::u8path(file));}
    catch(const static3d::Error& e) {
        throw Failure(e.reason==static3d::Problem::Polygon?Problem::Polygon:
            e.reason==static3d::Problem::Limit?Problem::Limit:Problem::Syntax,e.line,p.mtl);
    }
}
}
