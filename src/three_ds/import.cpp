#include "import.h"
#include "../static3d/data.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <set>

namespace three_ds {
namespace {
namespace fs=std::filesystem;
using V=static3d::Vec;
constexpr auto limit=Issue::Limit,unsupported=Issue::Unsupported;
void check(bool ok,Issue reason=Issue::Data){if(!ok)throw Error(reason);}

// Every read is confined to the current chunk, including strings and nested headers.
struct Reader {
    const unsigned char *p,*end;
    size_t left()const{return size_t(end-p);}
    unsigned byte(){check(p!=end);return *p++;}
    unsigned word(){auto a=byte();return a|(byte()<<8);}
    uint32_t dword(){uint32_t a=word();return a|(uint32_t(word())<<16);}
    float real(){
        static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
        auto bits=dword();float f;std::memcpy(&f,&bits,4);
        check(std::isfinite(f) && std::abs(f)<=1e12);return f;
    }
    V vec(){return {real(),real(),real()};}
    std::string name(){
        auto start=p;
        while(byte())check(size_t(p-start)<=255 && p[-1]>=32);
        return std::string(reinterpret_cast<const char*>(start),size_t(p-start-1));
    }
    void done(){check(!left());}
};
struct Material {RGBA diffuse{};int texture=-1;};
struct Face {std::array<unsigned,3> vertex;int group=-1;};
struct Mesh {
    std::string name;
    std::vector<V> vertices;
    std::vector<std::array<float,2>> uv;
    std::vector<Face> faces;
    std::vector<std::string> groups;
    V origin{};
    bool rotatedBasis=false;
};
struct Node {
    std::string name,parent;
    V translation{};
    unsigned id=65535;
};
struct Import {
    obj::Model out;
    Scene& scene=out.scene;
    std::map<std::string,Material> materials;
    std::map<std::string,int> images;
    std::vector<Mesh> meshes;
    std::map<std::string,Node> nodes;
    std::vector<Node*> order;
    size_t count=0,triangles=0,work=0;
    bool editor=false,keyframes=false;

    template<class F>void chunks(Reader r,F fn){
        while(r.left()) {
            check(++count<=100000,limit);
            unsigned tag=r.word();
            auto n=r.dword();
            check(n>=6 && n-6<=r.left());
            Reader child{r.p,r.p+(n-6)};
            r.p=child.end;
            fn(tag,child);
        }
    }
    int texture(Reader r) {
        std::string path;
        chunks(r,[&](unsigned tag,Reader c){
            switch(tag){
            case 0xa300:check(path.empty());path=c.name();check(!path.empty());break;
            case 0xa351:check(c.word()==0,unsupported);break;
            case 0xa354:case 0xa356:case 0x31:check(c.real()==1,unsupported);break;
            case 0xa358:case 0xa35a:case 0xa35c:check(c.real()==0,unsupported);break;
            case 0x30:check(c.word()==100,unsupported);break;
            case 0xa353:c.real();break;
            default:check(false,unsupported);
            }
            c.done();
        });
        std::replace(path.begin(),path.end(),'\\','/');
        check(!path.empty() && path.front()!='/' && path.find(':')==path.npos,Issue::Path);
        auto rel=fs::u8path(path);
        check(!rel.has_root_path() && rel.has_filename(),Issue::Path);
        for(auto& part:rel)if(part!=".") {
            auto token=part.u8string();
            check(!token.empty() && token.back()!='.' && token.back()!=' ',Issue::Path);
        }
        auto [it,added]=images.emplace(path,int(images.size()));
        if(added) {
            check(images.size()<=64,limit);
            scene.textures.push_back({path,false,"Base",nullptr,0,"3DS diffuse"});
        }
        return it->second;
    }
    RGBA color(Reader r){
        RGBA result;
        bool linear=false,ordinary=false;
        chunks(r,[&](unsigned tag,Reader c){
            bool lin=tag==0x12 || tag==0x13;
            check(lin || tag==0x10 || tag==0x11,unsupported);
            auto& seen=lin?linear:ordinary;
            check(!seen);seen=true;
            auto read=[&](){
                float f=tag==0x10 || tag==0x13?c.real():c.byte()/255.f;
                check(f>=0 && f<=1);return f;
            };
            RGBA v{read(),read(),read(),1};
            if(lin || !linear)result=v;
            c.done();
        });
        check(linear || ordinary);return result;
    }
    void material(Reader r){
        check(materials.size()<2048,limit);
        std::string name;Material m;
        bool diffuse=false;
        chunks(r,[&](unsigned tag,Reader c){
            if(tag==0xa000){check(name.empty());name=c.name();c.done();check(!name.empty());}
            else if(tag==0xa020){check(!diffuse);m.diffuse=color(c);diffuse=true;}
            else if(tag==0xa200){check(m.texture<0);m.texture=texture(c);}
        });
        check(!name.empty() && materials.emplace(name,m).second);
    }
    void faces(Mesh& m,Reader r){
        unsigned n=r.word();
        check(n && m.faces.empty() && n*8<=r.left());
        check((triangles+=n)<=300000,limit);
        m.faces.resize(n);
        for(auto& f:m.faces){
            for(auto& v:f.vertex)v=r.word();
            r.word(); // edge flags
        }
        chunks(r,[&](unsigned tag,Reader c){
            if(tag==0x4130){
                auto name=c.name();auto k=c.word();
                check(!name.empty() && k*2==c.left());
                for(unsigned j=0;j<k;j++){
                    auto i=c.word();check(i<n && m.faces[i].group<0);
                    m.faces[i].group=int(m.groups.size());
                }
                m.groups.push_back(name);
            } else if(tag==0x4150)check(c.left()==4*n);
        });
    }
    void mesh(Reader r,std::string name){
        check(meshes.size()<4096,limit);
        auto& m=meshes.emplace_back();m.name=std::move(name);
        bool matrix=false;
        chunks(r,[&](unsigned tag,Reader c){
            if(tag==0x4110) {
                auto n=c.word();check(n && m.vertices.empty() && c.left()==12*n);
                check((scene.vertices+=n)<=1000000,limit);
                for(unsigned i=0;i<n;i++)m.vertices.push_back(c.vec());
            } else if(tag==0x4120)faces(m,c);
            else if(tag==0x4140) {
                auto n=c.word();check(n && m.uv.empty() && c.left()==8*n);
                for(unsigned i=0;i<n;i++) {
                    auto u=c.real(),v=c.real();
                    check(std::abs(u)<=1e6 && std::abs(v)<=1e6);
                    m.uv.push_back({u,1-v});
                }
            } else if(tag==0x4160) {
                check(!matrix);matrix=true;
                for(int i=0;i<9;i++)if(c.real()!=float(i%4==0))m.rotatedBasis=true;
                m.origin=c.vec();c.done();
            }
        });
        check(!m.vertices.empty() && !m.faces.empty());
        check(m.uv.empty() || m.uv.size()==m.vertices.size());
    }
    void object(Reader r){
        auto name=r.name();bool seen=false;
        chunks(r,[&](unsigned tag,Reader c){
            if(tag==0x4100){check(!seen);mesh(c,name);seen=true;}
            else if(tag==0x4010)check(false,unsupported); // hidden object
        });
    }
    void node(Reader r){
        check(order.size()<8192,limit);
        Node n;bool header=false,position=false;
        chunks(r,[&](unsigned tag,Reader c){
            switch(tag) {
            case 0xb030:check(n.id==65535);n.id=c.word();check(n.id!=65535);break;
            case 0xb010:{
                check(!header);header=true;n.name=c.name();
                c.word();c.word();auto parent=c.word();
                if(parent!=65535){
                    check(parent<order.size(),unsupported);
                    n.parent=order[parent]->name;
                }
                break;
            }
            case 0xb013:check(c.vec()==V{},unsupported);break;
            case 0xb020:
                check(!position);position=true;
                c.word();c.dword();c.dword();
                check(c.dword()==1 && c.dword()==0 && c.word()==0,unsupported);
                n.translation=c.vec();break;
            case 0xb014:return; // bounds
            default:check(false,unsupported);
            }
            c.done();
        });
        check(header && !n.name.empty() && (n.id==65535 || n.id==order.size()),unsupported);
        if(!n.parent.empty())for(int i=0;i<3;i++)n.translation[i]+=nodes.at(n.parent).translation[i];
        auto [it,added]=nodes.emplace(n.name,n);check(added,unsupported);
        order.push_back(&it->second);
    }
    void publish(Mesh& m){
        auto it=nodes.find(m.name);
        // Editor vertices are already in world space. A keyframer node instead
        // replaces the local frame. Only translation-only frames are accepted.
        if(it!=nodes.end()) {
            check(!m.rotatedBasis,unsupported);
            for(auto& p:m.vertices)for(int j=0;j<3;j++)
                p[j]+=it->second.translation[j]-m.origin[j];
        }
        ++scene.instances;
        if(!m.uv.empty())scene.uvSets=1;
        std::map<int,unsigned> parts;
        for(auto& f:m.faces){
            auto [part,added]=parts.emplace(f.group,unsigned(out.parts.size()));
            const std::string* label=f.group>=0?&m.groups[f.group]:nullptr;
            if(added) {
                check(out.parts.size()<8192,limit);
                out.parts.push_back({m.name,it==nodes.end()?"-":it->second.parent,label?*label:"-"});
                scene.hierarchy.push_back(m.name+(label?" "+*label:""));
            }
            Surface face;
            if(label) {
                auto mat=materials.find(*label);
                if(mat==materials.end())out.missing=true;
                else {face.base=mat->second.diffuse;face.texture=mat->second.texture;}
            }
            face.faceId=++scene.faces;
            face.uv=!m.uv.empty();
            if(face.uv)scene.uvFaces.push_back(face.faceId);
            else if(face.texture>=0)out.noUV=true;
            out.part.push_back(part->second);
            scene.surfaces.push_back(face);out.normalMap.push_back(-1);
            static3d::Data triangle;
            for(auto i:f.vertex){
                check(i<m.vertices.size());
                auto p=m.vertices[i];
                triangle.add({p},0);
                scene.corners.push_back({p[0],p[2],-p[1]});
                Attribute a;
                if(face.uv){a.u=m.uv[i][0];a.v=m.uv[i][1];}
                scene.attributes.push_back(a);out.normals.push_back({});
            }
            unsigned indices[]={0,1,2};
            static3d::polygon(triangle,indices,3,work,0);
        }
    }
    obj::Model run(const fs::path& path) {
        check(fs::is_regular_file(path));
        auto size=fs::file_size(path);check(size>=6 && size<=32u<<20,limit);
        std::vector<unsigned char> bytes(size);
        std::ifstream in(path,std::ios::binary);
        check(bool(in.read(reinterpret_cast<char*>(bytes.data()),size)));
        Reader root{bytes.data(),bytes.data()+bytes.size()};
        check(root.word()==0x4d4d && root.dword()==size);
        chunks(root,[&](unsigned tag,Reader c){
            if(tag==0x3d3d) {
                check(!editor);editor=true;
                chunks(c,[&](unsigned kind,Reader r){
                    if(kind==0xafff)material(r);
                    else if(kind==0x4000)object(r);
                    else if(kind==0x0100){check(r.real()==1,unsupported);r.done();}
                });
            } else if(tag==0xb000) {
                check(!keyframes);keyframes=true;
                chunks(c,[&](unsigned kind,Reader r){
                    if(kind==0xb002)node(r);
                    else check(kind==0xb00a || kind==0xb008 || kind==0xb009,unsupported);
                });
            }
        });
        check(!meshes.empty());
        std::set<std::string> used;
        for(auto& m:meshes){
            if(!nodes.empty())check(nodes.count(m.name) && used.insert(m.name).second,unsupported);
            publish(m);
        }
        scene.up="+Y";scene.materials=materials.size();scene.triangles=scene.faces;
        return std::move(out);
    }
};
}
obj::Model load(const std::string& path){
    try{return Import{}.run(fs::u8path(path));}
    catch(const static3d::Error&){throw Error(Issue::Data);}
}
}
