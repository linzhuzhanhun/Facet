#include "tree.h"

namespace web3d {
namespace {
using V=static3d::Vec;
V add(V a,V b){for(int i=0;i<3;++i) a[i]+=b[i];return a;}
V scale(V a,double x){for(auto& v:a) v*=x;return a;}
V unit(V p) {
    double l=std::hypot(p[0],p[1],p[2]);
    check(l>0 && std::isfinite(l),Issue::Geometry);
    return scale(p,1/l);
}
V read(const Values& a,size_t i=0) {
    check(i<a.size()/3,Issue::Index);
    return {a[i*3],a[i*3+1],a[i*3+2]};
}
struct Matrix {
    V col[3]={{1,0,0},{0,1,0},{0,0,1}};
    V operator*(V p) const {
        return add(add(scale(col[0],p[0]),scale(col[1],p[1])),scale(col[2],p[2]));
    }
    Matrix operator*(const Matrix& b) const {
        return {{*this*b.col[0],*this*b.col[1],*this*b.col[2]}};
    }
};
Matrix rotation(const Values& a,double factor) {
    if(a.empty()) return {};
    auto axis=unit(read(a));
    double angle=a[3]*factor;
    check(std::abs(angle)<=1e9,Issue::Geometry);
    double c=std::cos(angle),s=std::sin(angle);
    Matrix r;
    for(int i=0;i<3;++i) {
        auto v=scale(axis,axis[i]*(1-c));
        v[i]+=c;
        v[(i+1)%3]+=s*axis[(i+2)%3];
        v[(i+2)%3]-=s*axis[(i+1)%3];
        r.col[i]=v;
    }
    return r;
}
struct Pose {
    Matrix linear,normal;
    V offset{};
    bool mirror=false;
    Pose apply(const Node& n,double angle,bool xml) const {
        V c{},t{},s{1,1,1};
        if(!n.get("center").empty()) c=read(n.get("center"));
        if(!n.get("translation").empty()) t=read(n.get("translation"));
        if(!n.get("scale").empty()) s=read(n.get("scale"));
        auto r=rotation(n.get("rotation"),angle);
        auto so=rotation(n.get("scaleOrientation"),angle);
        auto back=rotation(n.get("scaleOrientation"),-angle);
        Matrix stretch,inverse;
        bool flip=mirror;
        for(int i=0;i<3;++i) {
            check((xml || s[i]>0) && std::abs(s[i])>=1e-12 && std::abs(s[i])<=1e12,Issue::Geometry);
            flip^=s[i]<0;
            stretch.col[i][i]=s[i];
            inverse.col[i][i]=1/s[i];
        }
        auto a=r*so*stretch*back;
        auto shift=add(add(c,t),scale(a*c,-1));
        return {linear*a,normal*r*so*inverse*back,add(offset,linear*shift),flip};
    }
};
static3d::Color8 rgb(V color) {
    static3d::Color8 out{};
    for(int i=0;i<3;++i) out[i]=uint8_t(std::lround(255*color[i]));
    out[3]=255;
    return out;
}
struct Channel {
    const Node* node;
    const Values& ids;
    bool perVertex;
    Channel(const Node& face,const char* type,const char* key,bool vertex):
        node(face.child(type)),ids(face.get(key)),perVertex(vertex) {
        check(node || ids.empty(),Issue::Index);
    }
    size_t index(size_t pos,unsigned vertex,size_t face) const {
        if(ids.empty()) return perVertex?vertex:face;
        size_t i=perVertex?pos:face;
        check(i<ids.size() && ids[i]>=0,Issue::Index);
        return size_t(ids[i]);
    }
};
// Feed generated face corners through the same pose, winding and budget checks as IFS.
struct Primitive {
    Node face,coord,normal,tex;
    void build(const Node& source) {
        coord.type="Coordinate";
        normal.type="Normal";
        face.children={&coord,&normal};
        auto& points=coord.fields["point"];
        auto& vectors=normal.fields["vector"];
        auto& ids=face.fields["coordIndex"];
        auto emit=[&](V p,V n) {
            ids.push_back(double(points.size()/3));
            points.insert(points.end(),p.begin(),p.end());
            vectors.insert(vectors.end(),n.begin(),n.end());
        };
        tex.type="TextureCoordinate";
        face.children.push_back(&tex);
        auto& uv=tex.fields["point"];
        if(source.type=="Box") {
            V size=source.get("size").empty()?V{2,2,2}:read(source.get("size"));
            for(double x:size) check(x>0,Issue::Dimension);
            for(int axis=0;axis<3;++axis) for(int sign:{-1,1}) {
                V n{};
                n[axis]=sign;
                int u=(axis+1)%3,v=(axis+2)%3;
                for(int i=0;i<4;++i) {
                    V p{};
                    p[axis]=sign*size[axis]/2;
                    p[u]=(i==1 || i==2?1:-1)*size[u]/2;
                    p[v]=(i<2?-sign:sign)*size[v]/2;
                    // Local outside view, before any mirrored instance transform.
                    double right=axis==0?-sign*p[2]:axis==2?sign*p[0]:p[0];
                    double up=axis==1?-sign*p[2]:p[1];
                    uv.push_back(right>0?1:0);
                    uv.push_back(up>0?1:0);
                    emit(p,n);
                }
                ids.push_back(-1);
            }
            return;
        }
        bool cone=source.type=="Cone";
        auto& radius=source.get(cone?"bottomRadius":"radius");
        double r=radius.empty()?1:radius[0];
        double h=source.get("height").empty()?1:source.get("height")[0]/2;
        check(r>0 && h>0,Issue::Dimension);
        constexpr int segments=32;
        V radial[segments];
        for(int i=0;i<segments;++i) {
            double a=2*3.141592653589793*i/segments;
            radial[i]={std::cos(a),0,std::sin(a)};
        }
        // U increases counterclockwise from -Z. Keep each sector on one
        // side of the seam, including its pole or apex midpoint.
        constexpr double step=1.0/segments;
        auto startU=[](int i) {
            return double((3*segments/4-i+segments-1)%segments+1)/segments;
        };
        if(source.type=="Sphere") {
            constexpr int bands=16;
            auto point=[&](int i,int k,double u) {
                double a=3.141592653589793*(double(k)/bands-.5);
                V n=scale(radial[i],k==0 || k==bands?0:std::cos(a));
                n[1]=std::sin(a);
                emit(scale(n,r),n);
                uv.insert(uv.end(),{u,double(k)/bands});
            };
            for(int k=0;k<bands;++k) for(int i=0;i<segments;++i) {
                int j=(i+1)%segments;
                double u=startU(i),mid=u-step/2;
                point(i,k,k==0?mid:u);
                point(i,k+1,k+1==bands?mid:u);
                // Each polar face has just one pole corner.
                if(k+1<bands) point(j,k+1,u-step);
                if(k>0) point(j,k,u-step);
                ids.push_back(-1);
            }
            return;
        }
        auto ring=[&](int i,int sign,bool cap) {
            auto p=scale(radial[i],r);
            p[1]=sign*h;
            // Project into the unit disk. Top looks up -Z, bottom up +Z.
            if(cap) uv.insert(uv.end(),{(1+radial[i][0])/2,(1-sign*radial[i][2])/2});
            emit(p,cap?V{0,double(sign),0}:radial[i]);
        };
        if(source.flag("side")) for(int i=0;i<segments;++i) {
            int j=(i+1)%segments;
            double u=startU(i),next=u-step;
            if(cone) {
                uv.insert(uv.end(),{u,0,u-step/2,1,next,0});
                auto slope=[&](V v) {
                    v=scale(v,2*h);
                    v[1]=r;
                    return unit(v);
                };
                // The apex has no unique normal. Use the sector bisector.
                emit(add(scale(radial[i],r),{0,-h,0}),slope(radial[i]));
                emit({0,h,0},slope(unit(add(radial[i],radial[j]))));
                emit(add(scale(radial[j],r),{0,-h,0}),slope(radial[j]));
                ids.push_back(-1);
                continue;
            }
            uv.insert(uv.end(),{u,0,u,1,next,1,next,0});
            ring(i,-1,false); ring(i,1,false);
            ring(j,1,false); ring(j,-1,false);
            ids.push_back(-1);
        }
        for(int sign:{-1,1}) if(!(cone && sign>0) && source.flag(sign<0?"bottom":"top")) {
            for(int i=0;i<segments;++i) ring(sign<0?i:segments-1-i,sign,true);
            ids.push_back(-1);
        }
        check(!ids.empty(),Issue::Geometry);
    }
};
struct Builder {
    Model m;
    size_t work=0,visits=0;
    std::set<const Node*> seen;
    std::map<const Node*,unsigned> occurrences;
    bool xml;
    double angle;
    void shape(const Node& n,const Pose& pose,const std::string& parent) {
        check(++m.shapes<=4096,Issue::Limit);
        Instance part;
        part.name=n.id.empty()?parent:n.id;
        part.mirrored=pose.mirror;
        auto material=rgb({.8,.8,.8});
        if(auto appearance=n.child("Appearance"))
            if(auto mat=appearance->child("Material"))
                if(!mat->get("diffuseColor").empty()) {
                    material=rgb(read(mat->get("diffuseColor")));
                    part.material=true;
                }
        auto f=n.child("IndexedFaceSet");
        auto original=f;
        Primitive generated;
        if(!f) {
            auto source=n.child("Box");
            if(!source) source=n.child("Cylinder");
            if(!source) source=n.child("Sphere");
            if(!source) source=n.child("Cone");
            check(source!=nullptr,Issue::Geometry);
            original=source;
            part.generated=true;
            generated.build(*source);
            f=&generated.face;
        }
        check(f && f->child("Coordinate"),Issue::Geometry);
        auto& coords=f->child("Coordinate")->get("point");
        auto& ids=f->get("coordIndex");
        auto& d=m.mesh;
        check(!ids.empty(),Issue::Index);
        Channel color(*f,"Color","colorIndex",f->flag("colorPerVertex"));
        Channel normal(*f,"Normal","normalIndex",f->flag("normalPerVertex"));
        Channel tex(*f,"TextureCoordinate","texCoordIndex",true);
        m.uvs|=tex.node!=nullptr;
        m.normals|=normal.node!=nullptr;
        part.type=original->type;
        if(n.id.empty() && !original->id.empty()) part.name=original->id;
        part.occurrence=++occurrences[original];
        part.first=d.triangles.size();
        part.beginCorner=d.vertices.size();
        part.colors=color.node!=nullptr;
        part.perVertex=color.perVertex;
        part.normals=normal.node!=nullptr;
        part.uv=tex.node!=nullptr;
        std::set<V> positions;
        std::set<unsigned> referenced;
        size_t face=0,pos=0;
        while(pos<ids.size()) {
            unsigned list[128],count=0;
            while(pos<ids.size() && ids[pos]!=-1) {
                check(count<128,Issue::Geometry);
                check(d.vertices.size()<500000,Issue::Limit);
                unsigned vertex=unsigned(ids[pos]);
                auto p=add(pose.offset,pose.linear*read(coords,vertex));
                Corner a;
                a.color=material;
                if(color.node) a.color=rgb(read(color.node->get("color"),color.index(pos,vertex,face)));
                if(normal.node) {
                    a.normal=unit(pose.normal*read(normal.node->get("vector"),normal.index(pos,vertex,face)));
                    a.hasNormal=true;
                }
                if(tex.node) {
                    auto& uv=tex.node->get("point");
                    auto i=tex.index(pos,vertex,face);
                    check(i<uv.size()/2 && std::abs(uv[2*i])<=1e12 && std::abs(uv[2*i+1])<=1e12,Issue::Index);
                    a.uv={uv[i*2],uv[i*2+1]};
                    a.hasUV=true;
                }
                list[count++]=unsigned(d.vertices.size());
                m.corners.push_back(a);
                d.add({p,a.color},0);
                if(part.generated) positions.insert(read(coords,vertex));
                else referenced.insert(vertex);
                if(d.vertices.size()==part.beginCorner+1) part.low=part.high=p;
                for(int k=0;k<3;++k) {
                    part.low[k]=std::min(part.low[k],p[k]);
                    part.high[k]=std::max(part.high[k],p[k]);
                }
                ++pos;
            }
            check(count>=3,Issue::Geometry);
            check((work+=count*count)<=50000000,Issue::Limit);
            if(pose.mirror!=!f->flag("ccw")) std::reverse(list,list+count);
            static3d::polygon(d,list,count,work,0);
            ++face;
            ++d.faces;
            if(pos<ids.size()) {
                for(auto channel:{&color,&normal,&tex})
                    if(channel->perVertex && !channel->ids.empty())
                        check(pos<channel->ids.size() && channel->ids[pos]==-1,Issue::Index);
                ++pos;
            }
        }
        for(auto channel:{&color,&normal,&tex})
            if(!channel->ids.empty())
                check(channel->ids.size()==(channel->perVertex?ids.size():face),Issue::Index);
        part.end=d.triangles.size();
        part.endCorner=d.vertices.size();
        part.vertices=part.generated?positions.size():referenced.size();
        m.instances.push_back(std::move(part));
    }
    void visit(const Node& n,Pose pose,int depth,const std::string& parent={}) {
        check(depth<=64 && ++visits<=50000,Issue::Limit);
        if(!seen.insert(&n).second) ++m.reuses;
        if(n.type=="Transform") pose=pose.apply(n,angle,xml);
        if(n.type=="Shape") shape(n,pose,parent);
        else for(auto c:n.children) visit(*c,pose,depth+1,n.id.empty()?parent:n.id);
    }
};
}
Model evaluate(const Tree& tree,const Node& root,bool xml) try {
    Builder b{};
    b.angle=tree.angle;
    b.xml=xml;
    b.m.meters=tree.meters;
    b.m.mesh.format=xml?"X3D":"VRML97";
    b.m.mesh.colored=true;
    b.visit(root,{},0);
    check(b.m.shapes>0,Issue::Geometry);
    return std::move(b.m);
} catch(const static3d::Error& e) {
    throw Error(e.reason==static3d::Problem::Limit?Issue::Limit:Issue::Geometry);
}
}
