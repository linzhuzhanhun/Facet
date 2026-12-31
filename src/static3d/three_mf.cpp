#include "data.h"
#ifndef FACET_3MF
namespace static3d {
Data threeMF(std::istream&) {throw Error(Problem::Missing3MF,0);}
}
#else
#include <zip.h>
#include <expat.h>
#include <memory>
#include <charconv>
#include <map>
#include <set>
#include <string>
#include <string_view>

namespace static3d {
namespace {
using S=std::string_view;
using Attr=const char**;
void check(bool ok,Problem p=Problem::Data){if(!ok)throw Error(p,0);}
constexpr auto limit=Problem::Limit,unsupported=Problem::Unsupported;
S attr(Attr a,S key,S fallback={}) {
    for(;*a;a+=2)if(key==a[0])return a[1];
    return fallback;
}
bool safe(S s) {
    if(s.empty() || s.size()>256 || s.find_first_of("\\:%?#")!=s.npos)return false;
    while(true) {
        auto i=s.find('/');
        auto part=s.substr(0,i);
        if(part.empty() || part=="." || part=="..")return false;
        if(i==s.npos)return true;
        s.remove_prefix(i+1);
    }
}
template<class T>T number(S s) {
    if(s.substr(0,1)=="+")s.remove_prefix(1);
    check(!s.empty());
    T v{};
    auto e=s.data()+s.size();
    auto r=std::from_chars(s.data(),e,v);
    check(r.ec==std::errc{} && r.ptr==e && std::isfinite(v));
    return v;
}
struct Matrix {
    double a[12]={1,0,0,0,1,0,0,0,1,0,0,0};
    Vec apply(Vec p,bool offset=true)const {
        Vec q{};
        for(int i=0;i<3;i++) {
            q[i]=p[0]*a[i]+p[1]*a[i+3]+p[2]*a[i+6]+(offset?a[i+9]:0);
            check(std::isfinite(q[i]) && std::abs(q[i])<=1e12);
        }
        return q;
    }
    Matrix child(const Matrix& local)const {
        Matrix result;
        for(int i=0;i<12;i+=3) {
            auto b=local.a+i;
            auto row=apply({b[0],b[1],b[2]},i==9);
            std::copy(row.begin(),row.end(),result.a+i);
        }
        return result;
    }
    double det()const{
        return a[0]*(a[4]*a[8]-a[5]*a[7])-a[1]*(a[3]*a[8]-a[5]*a[6])+a[2]*(a[3]*a[7]-a[4]*a[6]);
    }
};
struct Ref {
    unsigned id;
    Matrix m;
    explicit Ref(Attr a):id(number<unsigned>(attr(a,"objectid"))) {
        auto s=attr(a,"transform");
        if(!s.data())return;
        for(auto& v:m.a) {
            auto i=s.find_first_not_of(" \t\n\r");
            check(i!=s.npos);s.remove_prefix(i);
            auto end=s.find_first_of(" \t\n\r");
            v=number<double>(s.substr(0,end));check(std::abs(v)<=1e12);
            s.remove_prefix(std::min(end,s.size()));
        }
        check(s.find_first_not_of(" \t\n\r")==s.npos && m.det()!=0);
    }
};
struct Object {
    int state=0;
    std::vector<Vec> points;
    std::vector<std::array<unsigned,3>> faces;
    std::vector<Ref> children;
};
constexpr S core="http://schemas.microsoft.com/3dmanufacturing/core/2015/02";
constexpr S rel="http://schemas.openxmlformats.org/package/2006/relationships";
constexpr S types="http://schemas.openxmlformats.org/package/2006/content-types";
constexpr S modelType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml";
struct Reader3 {
    XML_Parser parser=nullptr;
    std::exception_ptr error;
    std::vector<std::string> stack;
    std::map<unsigned,Object> objects;
    std::vector<Ref> items;
    Object* object=nullptr;
    std::string target;
    S ns;
    bool content=false,resources=false,build=false;
    double mm=1;
    size_t vertices=0,faces=0,refs=0,instances=0,budget=0,events=0;
    Data out;
    void start(S name,Attr a) {
        check(++events<=2200000 && stack.size()<24 && name.size()<=256,limit);
        auto split=name.find('|');
        check(split!=name.npos && name.substr(0,split)==ns,unsupported);
        auto tag=name.substr(split+1);
        for(int i=0;a[i];i+=2) {
            check(i<64 && S(a[i+1]).size()<=2048,limit);
            S key=a[i];auto k=key.rfind('|');
            if(k!=key.npos)key.remove_prefix(k+1);
            check(key!="path" && key!="href" && key!="src" && key!="url" && key.substr(0,2)!="on",unsupported);
        }
        S parent=stack.empty()?S{}:S(stack.back());
        if(ns==types) {
            if(stack.empty())check(tag=="Types");
            else {
                check(parent=="Types" && (tag=="Default" || tag=="Override"));
                if((tag=="Default" && attr(a,"Extension")=="model") ||
                   (tag=="Override" && attr(a,"PartName")=="/"+target))
                    content|=attr(a,"ContentType")==modelType;
            }
        } else if(ns==rel) {
            if(stack.empty())check(tag=="Relationships");
            else {
                check(parent=="Relationships" && tag=="Relationship");
                auto path=attr(a,"Target");
                if(path.substr(0,1)=="/")path.remove_prefix(1);
                check(safe(path) && attr(a,"TargetMode","Internal")=="Internal",unsupported);
                auto kind=attr(a,"Type");
                if(kind=="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel") {
                    check(target.empty());target=path;
                } else check(kind=="http://schemas.openxmlformats.org/package/2006/relationships/metadata/thumbnail",unsupported);
            }
        } else if(stack.empty()) {
            check(tag=="model" && attr(a,"requiredextensions").empty(),unsupported);
            auto u=attr(a,"unit","millimeter");
            mm=u=="millimeter"?1:u=="inch"?25.4:u=="micron"?.001:u=="centimeter"?10:u=="foot"?304.8:u=="meter"?1000:0;
            check(mm>0,unsupported);
        } else if(parent=="model" && tag=="metadata") {
            // Inert text only.
        } else if(parent=="model" && tag=="resources") {
            check(!resources && !build);resources=true;
        } else if(parent=="resources" && tag=="object") {
            auto id=number<unsigned>(attr(a,"id"));
            check(id && !objects.count(id) && objects.size()<4096);
            check(attr(a,"type","model")=="model",unsupported);
            object=&objects[id];
        } else if(parent=="object" && (tag=="mesh" || tag=="components")) {
            check(!object->state);object->state=tag=="mesh"?1:4;
        } else if(parent=="mesh" && tag=="vertices") {
            check(object->state==1);object->state=2;
        } else if(parent=="vertices" && tag=="vertex") {
            check(++vertices<=maxPoints,limit);
            Vec p{number<double>(attr(a,"x")),number<double>(attr(a,"y")),number<double>(attr(a,"z"))};
            for(auto v:p)check(std::abs(v)<=1e12);
            object->points.push_back(p);
        } else if(parent=="mesh" && tag=="triangles") {
            check(object->state==2);object->state=3;
        } else if(parent=="triangles" && tag=="triangle") {
            check(++faces<=maxTriangles,limit);
            std::array<unsigned,3> t{number<unsigned>(attr(a,"v1")),number<unsigned>(attr(a,"v2")),number<unsigned>(attr(a,"v3"))};
            for(auto j:t)check(j<object->points.size(),Problem::Index);
            object->faces.push_back(t);
        } else if(parent=="components" && tag=="component") {
            check(++refs<=16384,limit);
            object->children.emplace_back(a);
            auto it=objects.find(object->children.back().id);
            check(it!=objects.end() && &it->second!=object);
        } else if(parent=="model" && tag=="build") {
            check(resources && !build);build=true;
        } else if(parent=="build" && tag=="item") {
            check(++refs<=16384,limit);
            items.emplace_back(a);check(objects.count(items.back().id));
        } else check(false,unsupported);
        stack.emplace_back(tag);
    }
    void parse(S data,S space) {
        ns=space;
        parser=XML_ParserCreateNS(nullptr,'|');check(parser,limit);
        std::unique_ptr<XML_ParserStruct,decltype(&XML_ParserFree)> owner(parser,XML_ParserFree);
        XML_SetUserData(parser,this);
        XML_SetStartDoctypeDeclHandler(parser,[](void* ctx,const char*,const char*,const char*,int){
            XML_StopParser(static_cast<Reader3*>(ctx)->parser,XML_FALSE);
        });
        XML_SetProcessingInstructionHandler(parser,[](void* ctx,const char*,const char*){
            XML_StopParser(static_cast<Reader3*>(ctx)->parser,XML_FALSE);
        });
        XML_SetElementHandler(parser,[](void* ctx,const char* name,Attr a){
            auto self=static_cast<Reader3*>(ctx);
            try { self->start(name,a); }
            catch(...) {self->error=std::current_exception();XML_StopParser(self->parser,XML_FALSE);}
        },[](void* ctx,const char*){
            auto self=static_cast<Reader3*>(ctx);
            if(!self->error)self->stack.pop_back();
        });
        auto result=XML_Parse(parser,data.data(),int(data.size()),XML_TRUE);
        if(error)std::rethrow_exception(error);
        check(result==XML_STATUS_OK && stack.empty());
    }
    void expand(const Ref& ref,const Matrix& parent,unsigned depth) {
        check(++instances<=16384 && depth<=32,limit);
        auto m=parent.child(ref.m);
        auto& o=objects.at(ref.id);
        for(auto& child:o.children)expand(child,m,depth+1);
        unsigned base=unsigned(out.vertices.size());
        check(base+o.points.size()<=maxPoints && out.faces+o.faces.size()<=maxTriangles,limit);
        for(auto p:o.points) {
            auto q=m.apply(p);for(auto& x:q)x*=mm;
            out.add({q},0);
        }
        double det=m.det();check(det!=0);
        for(auto t:o.faces) {
            for(auto& j:t)j+=base;
            if(det<0)std::swap(t[1],t[2]);
            polygon(out,t.data(),3,budget,0);++out.faces;
        }
    }
};
}
Data threeMF(std::istream& in) {
    in.seekg(0,std::ios::end);
    auto size=in.tellg();check(size>0 && size<=32*1024*1024,limit);
    in.seekg(0);
    std::string bytes(size_t(size),'\0');
    check(bool(in.read(bytes.data(),size)));
    auto source=zip_source_buffer_create(bytes.data(),bytes.size(),0,nullptr);
    check(source!=nullptr);
    std::unique_ptr<zip_t,decltype(&zip_discard)> z(
        zip_open_from_source(source,ZIP_RDONLY|ZIP_CHECKCONS,nullptr),zip_discard);
    if(!z){zip_source_free(source);check(false);}
    auto count=zip_get_num_entries(z.get(),0);
    check(count>=3 && count<=128,limit);
    std::set<std::string> names;
    uint64_t total=0;
    for(int i=0;i<count;i++) {
        zip_stat_t st{};
        check(zip_stat_index(z.get(),i,0,&st)==0 && st.name && safe(st.name));
        std::string key=st.name;
        for(auto& c:key)if(c>='A' && c<='Z')c+='a'-'A';
        check(names.insert(key).second);
        check(key=="_rels/.rels" || key=="[content_types].xml" ||
              (key.size()>6 && key.substr(key.size()-6)==".model") ||
              (key.size()>4 && key.substr(key.size()-4)==".png"),unsupported);
        check(!st.encryption_method && (st.comp_method==ZIP_CM_STORE || st.comp_method==ZIP_CM_DEFLATE),unsupported);
        check(st.size<=32u<<20 && (total+=st.size)<=48u<<20,limit);
    }
    auto read=[&](const char* name,unsigned cap) {
        zip_stat_t st{};
        check(zip_stat(z.get(),name,0,&st)==0 && st.size && st.size<=cap);
        std::unique_ptr<zip_file_t,decltype(&zip_fclose)> f(zip_fopen(z.get(),name,0),zip_fclose);
        check(bool(f));
        std::string xml(st.size,'\0');
        check(zip_fread(f.get(),xml.data(),xml.size())==zip_int64_t(xml.size()));
        char extra;check(zip_fread(f.get(),&extra,1)==0);
        return xml;
    };
    Reader3 r;
    r.parse(read("_rels/.rels",65536),rel);
    check(r.target.size()>6 && r.target.substr(r.target.size()-6)==".model");
    r.parse(read("[Content_Types].xml",65536),types);
    check(r.content);
    r.parse(read(r.target.c_str(),32u<<20),core);
    check(!r.items.empty());
    for(auto& pair:r.objects)check(!pair.second.faces.empty() || !pair.second.children.empty());
    for(auto& item:r.items)r.expand(item,Matrix{},1);
    r.out.format="3MF (mm)";
    return std::move(r.out);
}
}
#endif
