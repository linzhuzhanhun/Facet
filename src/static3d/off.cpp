#include "text.h"

namespace static3d {
namespace {
Vec sub(Vec a,Vec b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
Vec cross(Vec a,Vec b){
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
double dot(Vec a,Vec b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}

// Orient in the polygon plane. Reject uncertain predicates instead of
// emitting triangles for touching edges, coincident vertices or slivers.
void triangulate(Data& d,Reader& r,size_t& budget) {
    unsigned n=r.number<unsigned>(0);
    if (n<3 || n>128) r.fail(Problem::Polygon);
    if (r.words.size()!=n+1) r.fail(Problem::Layout);
    if (d.triangles.size()+n-2>maxTriangles || (budget+=n*n)>50000000) r.fail(Problem::Limit);
    unsigned ids[128];
    for (unsigned i=0;i<n;++i) {
        ids[i]=r.number<unsigned>(i+1,Problem::Index);
        if (ids[i]>=d.vertices.size()) r.fail(Problem::Index);
    }
    polygon(d,ids,n,budget,r.line);
}
}
void polygon(Data& d,const unsigned* ids,unsigned n,size_t& budget,int line) {
    auto reject=[&](Problem p){throw Error(p,line);};
    auto p=[&](unsigned i){return d.vertices[ids[i]].p;};
    Vec normal{};
    double span=0;
    for (unsigned i=1;i<n;++i) {
        auto v=sub(p(i),p(0));
        span=std::max(span,dot(v,v));
        if (i+1<n) {
            auto term=cross(v,sub(p(i+1),p(0)));
            for (int k=0;k<3;++k) normal[k]+=term[k];
        }
    }
    const double eps=span*1e-12;
    double length=std::sqrt(dot(normal,normal));
    if (!(length>eps)) reject(Problem::Polygon);
    for (double& k:normal) k/=length;
    auto orient=[&](unsigned a,unsigned b,unsigned c) {
        double area=dot(normal,cross(sub(p(b),p(a)),sub(p(c),p(a))));
        return area>eps?1:area< -eps?-1:0;
    };
    auto on=[&](unsigned a,unsigned b,unsigned c){
        return dot(sub(p(c),p(a)),sub(p(c),p(b)))<=eps;
    };
    bool convex=true;
    unsigned ring[128];
    for (unsigned i=0;i<n;++i) {
        ring[i]=i;
        if (std::abs(dot(normal,sub(p(i),p(0))))>std::sqrt(span)*1e-7) reject(Problem::Polygon);
        unsigned b=(i+1)%n;
        int turn=orient(i,b,(i+2)%n);
        if (!turn) reject(Problem::Polygon);
        if (turn<0) convex=false;
        for (unsigned j=i+2;j<n;++j) {
            unsigned k=(j+1)%n;
            if (k==i) continue;
            int u=orient(i,b,j),v=orient(i,b,k),w=orient(j,k,i),z=orient(j,k,b);
            if ((u*v<0 && w*z<0) || (!u && on(i,b,j)) || (!v && on(i,b,k)) ||
                (!w && on(j,k,i)) || (!z && on(j,k,b))) reject(Problem::Polygon);
        }
    }
    if (convex) {
        for (unsigned i=2;i<n;++i) d.triangles.push_back({ids[0],ids[i-1],ids[i]});
        return;
    }
    while (n>3) {
        bool cut=false;
        for (unsigned i=0;i<n;++i) {
            unsigned a=ring[(i+n-1)%n],b=ring[i],c=ring[(i+1)%n];
            if (orient(a,b,c)<=0) continue;
            if ((budget+=n)>50000000) reject(Problem::Limit);
            bool occupied=false;
            for (unsigned j=0;j<n;++j) {
                unsigned t=ring[j];
                if (t!=a && t!=b && t!=c && orient(a,b,t)>=0 && orient(b,c,t)>=0 && orient(c,a,t)>=0) {
                    occupied=true;
                    break;
                }
            }
            if (occupied) continue;
            d.triangles.push_back({ids[a],ids[b],ids[c]});
            std::move(ring+i+1,ring+n,ring+i);
            --n;
            cut=true;
            break;
        }
        if (!cut) reject(Problem::Polygon);
    }
    if (orient(ring[0],ring[1],ring[2])<=0) reject(Problem::Polygon);
    d.triangles.push_back({ids[ring[0]],ids[ring[1]],ids[ring[2]]});
}
Data off(std::istream& in) {
    Reader r(in);
    r.require();
    Data d;
    d.colored=r.words[0]=="COFF";
    if (!d.colored && r.words[0]!="OFF") r.fail(Problem::Unsupported);
    d.format=d.colored?"COFF":"OFF";
    if (r.words.size()==1) r.require();
    else r.words.erase(r.words.begin());
    if (r.words.size()!=3) r.fail(Problem::Layout);
    auto count=r.number<unsigned>(0);
    d.faces=r.number<unsigned>(1);
    r.number<unsigned>(2); // optional edge count hint, no separate edge table
    if (!count || count>maxPoints || d.faces>maxTriangles) r.fail(Problem::Limit);
    size_t columns=0;
    bool normalized=false,byteOnly=false;
    for (unsigned i=0;i<count;++i) {
        r.require();
        if (!i) {
            columns=r.words.size();
            if (d.colored ? (columns!=6 && columns!=7) : columns!=3) r.fail(Problem::Layout);
        }
        if (columns!=r.words.size()) r.fail(Problem::Layout);
        // Integer 0/1 rows may precede the first decimal in normalized files.
        if (d.colored && !normalized) {
            for (size_t k=3;k<columns;++k)
                normalized|=r.words[k].find_first_of(".eE")!=std::string_view::npos;
            if (normalized) {
                if (byteOnly) r.fail(Problem::Color);
                for (auto& v:d.vertices)
                    for (size_t k=0;k<columns-3;++k) v.color[k]*=255;
            }
        }
        auto v=r.vertex(normalized);
        if (!normalized)
            for (size_t k=0;k<columns-3;++k) byteOnly|=v.color[k]>1;
        d.add(v,r.line);
    }
    size_t budget=0;
    for (unsigned i=0;i<d.faces;++i) {r.require(); triangulate(d,r,budget);}
    if (r.next()) r.fail(Problem::Layout);
    return d;
}
}
