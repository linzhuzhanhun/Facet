#include "import.h"
#ifndef FACET_DAE
namespace dae {obj::Model load(const std::string&){throw Failure(Issue::Disabled);}}
#else
#include "xml.h"
#include "../static3d/data.h"
#include "../transform/core.h"
namespace dae {
namespace {
using namespace placement;
struct Frame {
    Mat m=axisMatrix();
    Vec t{};
    static Mat axisMatrix(){return {axis(0),axis(1),axis(2)};}
    Vec point(Vec p)const {
        auto q=mul(m,p);
        for(int i=0;i<3;i++)q[i]+=t[i];
        return q;
    }
    void append(const Frame& local) {
        t=point(local.t);m=compose(m,local.m);
        for(auto& row:m)for(auto f:row)check(std::abs(f)<=1e12);
        for(auto f:t)check(std::abs(f)<=1e12);
    }
    Mat cofactors()const {
        Mat c;
        for(int i=0;i<3;i++)for(int j=0;j<3;j++) {
            int a=(i+1)%3,b=(i+2)%3,u=(j+1)%3,v=(j+2)%3;
            c[i][j]=m[a][u]*m[b][v]-m[a][v]*m[b][u];
        }
        return c;
    }
};
struct Stream {
    std::vector<double> data;
    size_t count,stride,start;
    std::string layout;
    Vec read(unsigned i)const {
        check(i<count);
        auto p=data.data()+start+i*stride;
        return {p[0],p[1],layout.size()==3?p[2]:0};
    }
};
struct Input {Stream* source=nullptr;unsigned offset=0;};
struct Import:XML {
    obj::Model out;
    Scene& s=out.scene;
    size_t workPoly=0,scalarCount=0;
    std::map<Node*,Stream> cache;
    std::map<std::string,int> images;
    std::map<Stream*,bool> positions;
    Stream& stream(Node& src,S layout) {
        auto [it,inserted]=cache.try_emplace(&src);
        auto& st=it->second;
        if(!inserted){check(st.layout==layout);return st;}
        auto& ac=src.one("technique_common").one("accessor");
        auto& data=ref(ac.get("source"),"float_array");
        check(&data==&src.one("float_array"));
        st.count=number<unsigned>(ac.get("count"));
        st.stride=number<unsigned>(ac.get("stride","1"));
        st.start=number<unsigned>(ac.get("offset","0"));
        st.layout=layout;
        check(st.count && st.count<=1000000 && st.stride>=layout.size() && st.stride<=16,limit);
        check(ac.children.size()>=layout.size(),unsupported);
        for(size_t i=0;i<layout.size();i++) {
            auto& p=*ac.children[i];
            auto name=p.get("name");
            check(p.tag=="param" && p.get("type")=="float" &&
                (name==layout.substr(i,1) || (layout=="ST" && name==S("UV").substr(i,1))),unsupported);
        }
        auto n=number<unsigned>(data.get("count"));
        check((scalarCount+=n)<=4000000 && st.start<=n,limit);
        check(st.start+(st.count-1)*st.stride+layout.size()<=n);
        st.data=values<double>(data.text,n);check(st.data.size()==n);
        return st;
    }
    static S token(Node& n) {
        check(n.text.size()<=2048,limit);
        return trim(n.text);
    }
    int image(Node& profile,Node& tex) {
        auto param=[&](S sid)->Node& {
            Node* found=nullptr;charge(profile.children.size());
            for(auto& p:profile.children)if(p->tag=="newparam" && p->get("sid")==sid){check(!found);found=p.get();}
            check(found);return *found;
        };
        auto& sampler=param(tex.get("texture")).one("sampler2D");
        charge(sampler.children.size());
        for(auto& child:sampler.children)if(child->tag!="source") {
            if(child->tag=="wrap_s" || child->tag=="wrap_t")check(token(*child)=="WRAP",unsupported);
            else out.ignored=true;
        }
        auto& surface=param(token(sampler.one("source"))).one("surface");
        check(surface.get("type")=="2D",unsupported);
        auto& img=ref("#"+std::string(token(surface.one("init_from"))),"image");
        auto path=token(img.one("init_from"));
        check(!path.empty() && path.size()<=1024,unsafe);
        std::string decoded;
        for(size_t i=0;i<path.size();i++) {
            unsigned char c=path[i];
            if(c=='%') {
                check(i+2<path.size(),unsafe);
                unsigned x=0;auto p=path.data()+i+1;
                auto r=std::from_chars(p,p+2,x,16);check(r.ec==std::errc{} && r.ptr==p+2,unsafe);
                c=(unsigned char)x;i+=2;
            }
            check(c>=32 && c!=127 && c!=':' && c!='\\' && c!='?' && c!='#',unsafe);
            decoded+=char(c);
        }
        auto rel=fs::u8path(decoded);
        check(!rel.has_root_path() && rel.has_filename(),unsafe);
        for(auto& part:rel)if(part!=".") {
            auto v=part.u8string();check(!v.empty() && v.back()!='.' && v.back()!=' ',unsafe);
        }
        auto [it,added]=images.emplace(decoded,int(images.size()));
        if(added) {
            check(images.size()<=64,limit);
            s.textures.push_back({decoded,false,"Base",nullptr,0,"profile_COMMON.diffuse"});
        }
        return it->second;
    }
    Surface material(Node& bind,std::string& label) {
        auto& mat=ref(bind.get("target"),"material");
        label=mat.get("name",mat.get("id").c_str());
        auto& effect=ref(mat.one("instance_effect").get("url"),"effect");
        auto& profile=effect.one("profile_COMMON");
        auto& technique=profile.one("technique");
        check(technique.children.size()==1,unsupported);
        auto& shader=*technique.children.front();
        check(shader.tag=="lambert" || shader.tag=="phong" || shader.tag=="blinn",unsupported);
        auto& diffuse=shader.one("diffuse");
        Surface f;f.base={};
        check(diffuse.children.size()==1,unsupported);
        if(auto c=diffuse.find("color")) {
            auto rgba=values<double>(c->text,4);check(rgba.size()==4);
            for(auto v:rgba)check(v>=0 && v<=1);
            f.base={float(rgba[0]),float(rgba[1]),float(rgba[2]),1};
        } else {
            auto& tex=diffuse.one("texture");
            check(tex.children.empty(),unsupported);
            charge(bind.children.size());
            for(auto& b:bind.children) {
                check(b->tag=="bind_vertex_input" && b->get("input_semantic")=="TEXCOORD" &&
                    b->get("semantic")==tex.get("texcoord") && b->get("input_set","0")=="0",unsupported);
            }
            f.texture=image(profile,tex);
        }
        return f;
    }
    void primitive(Node& p,const Frame& w,Surface face) {
        charge(p.children.size());
        Input pos,uv,norm;
        unsigned stride=0;
        for(auto& e:p.children) {
            if(e->tag!="input") {
                check(e->tag=="p" || (p.tag=="polylist" && e->tag=="vcount"),unsupported);
                continue;
            }
            unsigned off=number<unsigned>(e->get("offset"));
            check(off<8 && e->get("set","0")=="0",unsupported);
            stride=std::max(stride,off+1);
            auto semantic=e->get("semantic"),url=e->get("source");
            if(semantic=="VERTEX") {
                auto& v=ref(url,"vertices");
                check(!pos.source && v.children.size()==1 && v.one("input").get("semantic")=="POSITION",unsupported);
                pos={&stream(ref(v.one("input").get("source"),"source"),"XYZ"),off};
            } else if(semantic=="NORMAL" && !norm.source)norm={&stream(ref(url,"source"),"XYZ"),off};
            else if(semantic=="TEXCOORD" && !uv.source)uv={&stream(ref(url,"source"),"ST"),off};
            else check(false,unsupported);
        }
        check(pos.source);
        if(positions.emplace(pos.source,true).second)s.vertices+=pos.source->count;
        face.uv=uv.source!=nullptr;
        if(face.uv)s.uvSets=1;
        else if(face.texture>=0)out.noUV=true;
        auto count=number<unsigned>(p.get("count"));
        check(count && count<=300000,limit);
        auto sizes=p.tag=="triangles"?std::vector<unsigned>(count,3):values<unsigned>(p.one("vcount").text,count);
        check(sizes.size()==count);
        size_t total=0;
        for(auto n:sizes){check(n>=3 && n<=128,unsupported);total+=n;}
        check(total+s.corners.size()<=900000,limit);
        auto indices=values<unsigned>(p.one("p").text,total*stride);
        check(indices.size()==total*stride);
        auto cof=w.cofactors();
        double det=0;for(int i=0;i<3;i++)det+=cof[0][i]*w.m[0][i];
        check(det!=0 && std::isfinite(det));
        size_t cursor=0;
        for(auto n:sizes) {
            check(s.corners.size()+3*(n-2)<=900000 && (workPoly+=n*n)<=50000000,limit);
            static3d::Data poly;
            unsigned local[128];
            for(unsigned j=0;j<n;j++) {
                local[j]=j;
                auto v=w.point(pos.source->read(indices[cursor+j*stride+pos.offset]));
                poly.add({v},0);
            }
            static3d::polygon(poly,local,n,workPoly,0);
            face.faceId=++s.faces;
            if(face.uv)s.uvFaces.push_back(s.faces);
            out.part.push_back(unsigned(out.parts.size()-1));
            for(auto tri:poly.triangles) {
                if(det<0)std::swap(tri[1],tri[2]);
                s.surfaces.push_back(face);out.normalMap.push_back(-1);
                for(auto j:tri) {
                    auto v=poly.vertices[j].p;
                    s.corners.push_back({v[0],v[1],v[2]});
                    Attribute a;
                    if(uv.source) {
                        auto st=uv.source->read(indices[cursor+j*stride+uv.offset]);
                        check(std::abs(st[0])<=1e6 && std::abs(st[1])<=1e6);
                        a.u=float(st[0]);a.v=float(1-st[1]);
                    }
                    s.attributes.push_back(a);
                    Point normal{};
                    if(norm.source) {
                        auto q=mul(cof,norm.source->read(indices[cursor+j*stride+norm.offset]));
                        double len=std::copysign(std::hypot(q[0],q[1],q[2]),det);
                        check(std::isfinite(len) && len!=0);
                        normal={q[0]/len,q[1]/len,q[2]/len};
                    }
                    out.normals.push_back(normal);
                }
            }
            cursor+=n*stride;
        }
    }
    void instance(Node& inst,const Frame& w,const std::string& name) {
        auto& geo=ref(inst.get("url"),"geometry");
        auto& mesh=geo.one("mesh");
        check(++s.instances<=4096,limit);
        std::map<std::string,Node*> bindings;
        if(auto bind=inst.find("bind_material"))
            for(auto& b:bind->one("technique_common").children) {
                check(b->tag=="instance_material" && bindings.emplace(b->get("symbol"),b.get()).second);
            }
        charge(mesh.children.size());
        auto before=s.faces;
        for(auto& part:mesh.children) {
            if(part->tag=="vertices" || part->tag=="source" || part->tag=="extra")continue;
            check(part->tag=="triangles" || part->tag=="polylist",unsupported);
            check(out.parts.size()<8192,limit);
            auto symbol=part->get("material");
            Surface face;
            std::string label="-";
            auto it=bindings.find(symbol);
            if(it!=bindings.end())face=material(*it->second,label);
            else if(!symbol.empty())out.missing=true;
            out.parts.push_back({name,geo.get("id"),label});
            s.hierarchy.push_back(name+" "+label);
            primitive(*part,w,face);
        }
        check(s.faces>before);
    }
    void visit(Node& node,Frame w) {
        for(auto& el:node.children) {
            auto& k=el->tag;
            if(k=="node" || k=="instance_geometry" || k=="extra" ||
                k=="instance_camera" || k=="instance_light")continue;
            auto v=values<double>(el->text,16);
            Frame local;
            if(k=="matrix") {
                check(v.size()==16 && v[12]==0 && v[13]==0 && v[14]==0 && v[15]==1);
                for(int i=0;i<3;i++) {
                    for(int j=0;j<3;j++)local.m[i][j]=v[4*i+j];
                    local.t[i]=v[4*i+3];
                }
            } else if(k=="rotate") {
                check(v.size()==4);
                double len=std::hypot(v[0],v[1],v[2]);
                check(len>0 && std::isfinite(len) && std::abs(v[3])<=1e8);
                local.m=rotation({v[0]/len,v[1]/len,v[2]/len},v[3]);
            } else if(k=="scale" || k=="translate") {
                check(v.size()==3);
                for(int j=0;j<3;j++)(k=="scale"?local.m[j][j]:local.t[j])=v[j];
            } else check(false,unsupported);
            w.append(local);
        }
        auto name=node.get("name",node.get("id","-").c_str());
        for(auto& c:node.children) {
            if(c->tag=="node")visit(*c,w);
            else if(c->tag=="instance_geometry")instance(*c,w,name);
        }
    }
    obj::Model run(const std::string& path) {
        parse(fs::u8path(path));
        auto& root=doc.one("COLLADA");
        auto version=root.get("version");
        check(version=="1.4.0" || version=="1.4.1",unsupported);
        auto& asset=root.one("asset");
        auto unit=asset.find("unit"),up=asset.find("up_axis");
        double meters=unit?number<double>(unit->get("meter","1")):1;
        check(meters>0 && meters<=1e6);
        auto axisName=up?trim(up->text):S("Y_UP");
        Frame frame;
        if(axisName=="Z_UP")frame.m={Vec{1,0,0},Vec{0,0,1},Vec{0,-1,0}};
        else if(axisName=="X_UP")frame.m={Vec{0,-1,0},Vec{1,0,0},Vec{0,0,1}};
        else check(axisName=="Y_UP",unsupported);
        for(auto& row:frame.m)for(auto& x:row)x*=meters;
        s.metersPerUnit=1;s.up="+Y";
        auto& scene=ref(root.one("scene").one("instance_visual_scene").get("url"),"visual_scene");
        for(auto& c:scene.children) {
            if(c->tag=="node")visit(*c,frame);
            else check(c->tag=="extra" || c->tag=="asset",unsupported);
        }
        check(!s.corners.empty());
        for(auto& entry:ids)if(entry.second->tag=="material")s.materials++;
        s.triangles=s.surfaces.size();
        return std::move(out);
    }
};
}
obj::Model load(const std::string& file){return Import{}.run(file);}
}
#endif
