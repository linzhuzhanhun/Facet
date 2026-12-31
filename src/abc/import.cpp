#include "model.h"
#include <Alembic/AbcGeom/All.h>
#include <Alembic/AbcCoreOgawa/All.h>
#include <filesystem>
#include <set>

namespace abc {
namespace G=Alembic::AbcGeom;
using Matrix=Imath::M44d;
using Selector=G::ISampleSelector;
namespace {
constexpr size_t cap=1000000;
void check(bool ok,Problem p=Problem::Read) {if(!ok) throw Error(p);}
template<class P>
auto array(P prop,const Selector& at,size_t limit=cap) {
    check(prop.valid() && prop.getNumSamples());
    Alembic::Util::Dimensions dims;
    prop.getDimensions(dims,at);
    check(dims.rank()==1 && dims[0]<=limit,Problem::Limit);
    auto a=prop.getValue(at);
    check(a && a->size()==dims[0]);
    return a;
}
// Read indices separately: never expand an unvalidated geometry parameter.
template<class Param,class Store>
void attributes(Param param,const Selector& at,const Frame& f,size_t base,size_t positionCount,
                const G::Int32ArraySample& indices,const G::Int32ArraySample& counts,Store store) {
    check(param.getArrayExtent()==1,Problem::Attribute);
    auto values=array(param.getValueProperty(),at);
    auto scope=param.getScope();
    G::UInt32ArraySamplePtr map;
    if(param.isIndexed()) map=array(param.getIndexProperty(),at);
    size_t expected=0;
    switch(scope) {
        case G::kVertexScope: case G::kVaryingScope: expected=positionCount; break;
        case G::kFacevaryingScope: expected=indices.size(); break;
        case G::kUniformScope: expected=counts.size(); break;
        case G::kConstantScope: expected=1; break;
        default: throw Error(Problem::Attribute);
    }
    check((map?map->size():values->size())==expected && base+indices.size()==f.corners.size(),Problem::Attribute);
    size_t j=0;
    for(size_t face=0;face<counts.size();++face) {
        for(int k=0;k<counts[face];++k,++j) {
            size_t i=scope==G::kFacevaryingScope?j:scope==G::kUniformScope?face:
                     scope==G::kConstantScope?0:size_t(indices[j]);
            if(map) i=(*map)[i];
            check(i<values->size(),Problem::Attribute);
            store(base+j,(*values)[i]);
        }
    }
}
size_t remaining(const Frame& f) {
    return cap-f.positions-f.points.size()-f.controls.size();
}
static3d::Vec transform(const Matrix& world,Imath::V3f v) {
    Imath::V3d q;
    world.multVecMatrix(Imath::V3d(v),q);
    for(int k=0;k<3;++k) check(std::abs(q[k])<=1e12,Problem::Limit);
    return {q.x,q.y,q.z};
}
void appendPositions(const G::P3fArraySample& p,const Matrix& world,Frame& f,
                     std::vector<static3d::Vec>& out) {
    for(size_t i=0;i<p.size();++i) {
        out.push_back(transform(world,p[i]));
        f.bounds.add(out.back());
    }
}
void appendPoints(G::IPointsSchema& points,const Matrix& world,const Selector& at,Frame& f) {
    auto p=array(points.getPositionsProperty(),at,remaining(f));
    auto ids=array(points.getIdsProperty(),at);
    check(ids->size()==p->size(),Problem::Index);
    appendPositions(*p,world,f,f.points);
}
void appendCurves(G::ICurvesSchema& curves,G::IScalarProperty& type,
                  const Matrix& world,const Selector& at,Frame& f) {
    // Read the Ogawa schema tag separately to avoid loading optional arrays.
    uint8_t tag[4]{};
    type.get(tag,at);
    if(tag[0]!=G::kLinear || (tag[1]!=G::kNonPeriodic && tag[1]!=G::kPeriodic)
       || curves.getPositionWeightsProperty().valid()) {
        ++f.unsupported;
        return;
    }
    bool closed=tag[1]==G::kPeriodic;
    auto p=array(curves.getPositionsProperty(),at,remaining(f));
    auto counts=array(curves.getNumVerticesProperty(),at,cap/2);
    size_t used=0;
    for(size_t i=0;i<counts->size();++i) {
        int count=(*counts)[i];
        check(count>=2 && used+count<=p->size(),Problem::Index);
        f.strands.push_back({unsigned(f.controls.size()+used),unsigned(count),closed});
        used+=count;
    }
    check(used==p->size(),Problem::Index);
    appendPositions(*p,world,f,f.controls);
}
void append(G::IPolyMeshSchema& mesh,const Matrix& world,const Selector& at,Frame& f,size_t& work) {
    auto& d=f.mesh;
    size_t base=d.vertices.size();
    auto p=array(mesh.getPositionsProperty(),at,remaining(f));
    auto idx=array(mesh.getFaceIndicesProperty(),at,cap-base);
    auto counts=array(mesh.getFaceCountsProperty(),at,cap/3);
    if(!counts->size() && !idx->size() && !p->size()) return;
    check(counts->size() && p->size(),Problem::Index);
    f.positions+=p->size();
    ++f.meshes;
    f.corners.resize(base+idx->size());
    size_t j=0;
    for(size_t face=0;face<counts->size();++face) {
        int n=(*counts)[face];
        check(n>=3 && n<=128 && j+n<=idx->size(),Problem::Index);
        check((work+=n*n)<=50000000,Problem::Limit);
        unsigned ids[128];
        for(int k=0;k<n;++k,++j) {
            int id=(*idx)[j];
            check(id>=0 && size_t(id)<p->size(),Problem::Index);
            auto q=transform(world,(*p)[id]);
            ids[k]=unsigned(base+j);
            d.add({q},0);
        }
        static3d::polygon(d,ids,n,work,0);
        ++d.faces;
    }
    check(j==idx->size(),Problem::Index);
    if(auto uv=mesh.getUVsParam()) {
        attributes(uv,at,f,base,p->size(),*idx,*counts,[&](size_t i,auto v){
            check(std::isfinite(v.x)&&std::isfinite(v.y),Problem::Attribute);
            f.corners[i].uv={v.x,v.y};
            f.corners[i].hasUV=true;
        });
        ++f.uvs;
    }
    if(auto normal=mesh.getNormalsParam()) {
        auto inv=world.inverse(true).transposed();
        attributes(normal,at,f,base,p->size(),*idx,*counts,[&](size_t i,auto v){
            Imath::V3d q;
            inv.multDirMatrix(Imath::V3d(v),q);
            double length=q.length();
            check(length>0 && std::isfinite(length),Problem::Attribute);
            q/=length;
            f.corners[i].normal={float(q.x),float(q.y),float(q.z)};
            f.corners[i].hasNormal=true;
        });
        ++f.normals;
    }
}
}
struct Archive::Impl {
    struct Node {
        int parent=-1;
        G::IXformSchema xf;
        G::IPolyMeshSchema mesh;
        G::IPointsSchema points;
        G::ICurvesSchema curves;
        G::IScalarProperty type;
        G::IVisibilityProperty visibility;
    };
    G::IArchive file;
    std::vector<Node> nodes;
    std::set<double> stamps;
    size_t budget=0,bytes=0,shapes=0;
    double single=0;
    template<class Prop> void collect(Prop prop) {
        if(!prop.valid()) return;
        size_t n=prop.getNumSamples();
        check(n<=50000 && (budget+=n)<=500000,Problem::Limit);
        for(size_t i=0;i<n;++i) {
            double t=prop.getTimeSampling()->getSampleTime(i);
            check(std::isfinite(t) && std::abs(t)<1e10);
            if(n==1) single=t;
            else stamps.insert(t);
            check(stamps.size()<=50000,Problem::Limit);
        }
    }
    template<class Param> void param(Param a) {
        if(!a.valid()) return;
        collect(a.getValueProperty());
        if(a.isIndexed()) collect(a.getIndexProperty());
    }
    void visit(G::IObject obj,int parent,unsigned depth,Archive& out) {
        check(depth<=64 && nodes.size()<10000 && obj.getNumChildren()<=10000,Problem::Limit);
        check(!obj.isInstanceRoot(),Problem::Schema);
        auto path=obj.getFullName();
        check(path.size()<=1024 && (bytes+=path.size())<=1048576,Problem::Limit);
        out.paths.push_back(path);
        int id=int(nodes.size());
        auto& n=nodes.emplace_back();
        n.parent=parent;
        n.visibility=G::GetVisibilityProperty(obj);
        collect(n.visibility);
        if(G::IXform::matches(obj.getHeader())) {
            n.xf=G::IXform(obj,G::kWrapExisting).getSchema();
            collect(n.xf);
        } else if(G::IPolyMesh::matches(obj.getHeader())) {
            n.mesh=G::IPolyMesh(obj,G::kWrapExisting).getSchema();
            auto& s=n.mesh;
            ++shapes;
            collect(s.getFaceCountsProperty());
            collect(s.getFaceIndicesProperty());
            collect(s.getPositionsProperty());
            param(s.getNormalsParam());
            param(s.getUVsParam());
        } else if(G::IPoints::matches(obj.getHeader())) {
            ++shapes;
            n.points=G::IPoints(obj,G::kWrapExisting).getSchema();
            collect(n.points.getPositionsProperty());
            collect(n.points.getIdsProperty());
        } else if(G::ICurves::matches(obj.getHeader())) {
            ++shapes;
            n.curves=G::ICurves(obj,G::kWrapExisting).getSchema();
            n.type=G::IScalarProperty(n.curves,"curveBasisAndType");
            auto dt=n.type.getDataType();
            check(dt.getPod()==Alembic::Util::kUint8POD && dt.getExtent()==4,Problem::Curve);
            collect(n.type);
            collect(n.curves.getPositionsProperty());
            collect(n.curves.getNumVerticesProperty());
        } else ++out.skipped;
        for(size_t i=0;i<obj.getNumChildren();++i) visit(obj.getChild(i),id,depth+1,out);
    }
};
Archive::Archive(const std::string& path) try :impl(std::make_shared<Impl>()) {
    auto file=std::filesystem::u8path(path);
    check(std::filesystem::is_regular_file(file));
    check(std::filesystem::file_size(file)<=256ull*1024*1024,Problem::Limit);
    impl->file=G::IArchive(Alembic::AbcCoreOgawa::ReadArchive(),path,G::ErrorHandler::kThrowPolicy);
    auto top=impl->file.getTop();
    check(top.getNumChildren()<=10000,Problem::Limit);
    for(size_t i=0;i<top.getNumChildren();++i) impl->visit(top.getChild(i),-1,1,*this);
    check(impl->shapes>0,Problem::Schema);
    times.assign(impl->stamps.begin(),impl->stamps.end());
    if(times.empty()) times.push_back(impl->single);
    impl->stamps.clear();
} catch(const Error&) {throw;} catch(...) {throw Error(Problem::Read);}

Frame Archive::sample(size_t index) const try {
    Selector at(times.at(index),Selector::kFloorIndex);
    Frame f;
    size_t work=0;
    std::vector<Matrix> transforms;
    std::vector<bool> hidden;
    for(auto& node:impl->nodes) {
        Matrix m=node.parent<0?Matrix():transforms[node.parent];
        bool hide=node.parent>=0 && hidden[node.parent];
        if(node.visibility.valid()) {
            auto v=node.visibility.getValue(at);
            if(v!=G::kVisibilityDeferred) hide=v==G::kVisibilityHidden;
        }
        hidden.push_back(hide);
        if(node.xf.valid()) {
            auto x=node.xf.getValue(at);
            m=x.getInheritsXforms()?x.getMatrix()*m:x.getMatrix();
            for(int i=0;i<4;++i) for(int j=0;j<4;++j) check(std::isfinite(m[i][j]));
            check(m[0][3]==0 && m[1][3]==0 && m[2][3]==0 && m[3][3]==1,Problem::Schema);
        }
        transforms.push_back(m);
        if(hide) continue;
        if(node.mesh.valid()) append(node.mesh,m,at,f,work);
        if(node.points.valid()) appendPoints(node.points,m,at,f);
        if(node.curves.valid()) appendCurves(node.curves,node.type,m,at,f);
    }
    if(f.meshes) {f.bounds.add(f.mesh.low); f.bounds.add(f.mesh.high);}
    check(f.unsupported!=impl->shapes,Problem::Curve);
    return f;
} catch(const Error&) {throw;} catch(const static3d::Error& e) {
    throw Error(e.reason==static3d::Problem::Polygon?Problem::Polygon:Problem::Limit);
} catch(...) {throw Error(Problem::Read);}
}
