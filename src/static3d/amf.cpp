#include "data.h"
#ifndef FACET_AMF
namespace static3d { Data amf(std::istream&) { throw Error(Problem::MissingAMF,0); } }
#else
#include <expat.h>
#ifdef FACET_AMF_ZIP
#include <zip.h>
#endif
#include <charconv>
#include <map>
#include <memory>
#include <string>
#include <string_view>

namespace static3d {
namespace {
using S=std::string_view;
using Attr=const char**;
constexpr auto unsupported=Problem::Unsupported,limit=Problem::Limit;
constexpr size_t cap=32u<<20;
void require(bool ok,Problem why=Problem::Data){if(!ok)throw Error(why,0);}
std::string unpack(S bytes){
#ifndef FACET_AMF_ZIP
    throw Error(Problem::MissingZip,0);
#else
    // Single member, ordinary ZIP without comments or ZIP64.
    require(bytes.size()>=22);
    S end=bytes.substr(bytes.size()-22);
    require(end.substr(0,12)==S("PK\005\006\0\0\0\0\1\0\1\0",12) &&
            !end[20] && !end[21],unsupported);
    auto src=zip_source_buffer_create(bytes.data(),bytes.size(),0,nullptr);
    require(src);
    std::unique_ptr<zip_t,decltype(&zip_discard)> z(
        zip_open_from_source(src,ZIP_RDONLY|ZIP_CHECKCONS,nullptr),zip_discard);
    if(!z){zip_source_free(src);throw Error(Problem::Data,0);}
    zip_stat_t st{};
    require(zip_get_num_entries(z.get(),0)==1 && !zip_stat_index(z.get(),0,0,&st) && st.name);
    S name=st.name;
    require(name.size()>4 && name.size()<=255 && name.find_first_of("/\\:")==S::npos &&
            (name.substr(name.size()-4)==".amf" || name.substr(name.size()-4)==".AMF") &&
            !st.encryption_method && (st.comp_method==0 || st.comp_method==8),unsupported);
    zip_uint8_t os;zip_uint32_t attr;
    require(!zip_file_get_external_attributes(z.get(),0,0,&os,&attr) &&
            !(os==ZIP_OPSYS_UNIX && (attr>>28)==10),unsupported);
    require(st.size && st.size<=cap,limit);
    std::unique_ptr<zip_file_t,decltype(&zip_fclose)> f(zip_fopen_index(z.get(),0,0),zip_fclose);
    std::string xml(st.size,' ');
    char extra;
    require(f && zip_fread(f.get(),xml.data(),xml.size())==zip_int64_t(xml.size()) &&
            zip_fread(f.get(),&extra,1)==0);
    return xml;
#endif
}
template<class T>T number(S s){
    auto i=s.find_first_not_of(" \t\r\n");
    require(i!=S::npos);
    s=s.substr(i,s.find_last_not_of(" \t\r\n")-i+1);
    if(s.front()=='+'){s.remove_prefix(1);require(!s.empty() && s.front()!='-');}
    T v{};
    auto r=std::from_chars(s.data(),s.data()+s.size(),v);
    require(r.ec==std::errc{} && r.ptr==s.data()+s.size() && std::isfinite(v));
    return v;
}
struct Object {
    std::vector<Vec> pos;
    std::vector<std::array<unsigned,3>> faces;
    bool used=false;
};
struct Instance {unsigned id; Vec delta{};};
struct Reader {
    XML_Parser parser{};
    std::exception_ptr failure;
    std::vector<std::string> stack;
    std::map<unsigned,Object> objects;
    Object* obj=nullptr;
    std::vector<Instance> refs;
    double mm=1;
    unsigned group=0,mask=0,axis=0;
    bool grouped=false,scalar=false;
    std::string text;
    Vec point{};
    std::array<unsigned,3> face{};
    size_t events=0,points=0,faces=0,volumeStart=0;
    void start(S t,Attr a){
        require(++events<=4000000 && stack.size()<10 && t.size()<64,limit);
        S p=stack.empty()?S{}:S(stack.back());
        S id;
        for(;*a;a+=2){
            S k=a[0],v=a[1];
            require(v.size()<=512,limit);
            if(t=="amf" && k=="unit"){
                if(v=="meter")mm=1000;
                else if(v=="inch")mm=25.4;
                else if(v=="micron")mm=.001;
                else if(v=="feet")mm=304.8;
                else require(v=="millimeter",unsupported);
            }else if(t=="amf" && k=="version")require(v=="1.0"||v=="1.1"||v=="1.2",unsupported);
            else if((k=="id" && (t=="object"||t=="constellation")) ||
                    (k=="objectid" && t=="instance"))id=v;
            else require(t=="metadata" && k=="type",unsupported);
        }
        if(p.empty())require(t=="amf");
        else if(t=="metadata" && (p=="amf" || p=="object" || p=="volume")){}
        else if(p=="amf" && t=="object"){
            require(!grouped && objects.size()<4096,limit);
            auto r=objects.try_emplace(number<unsigned>(id));
            require(r.second);obj=&r.first->second;
        }else if(p=="amf" && t=="constellation"){
            require(!grouped,unsupported);
            grouped=true;group=number<unsigned>(id);require(!objects.count(group));
        }else if(p=="constellation" && t=="instance"){
            require(refs.size()<8192,limit);refs.push_back({number<unsigned>(id)});mask=0;
        }else if((p=="object" && t=="mesh")||(p=="mesh" && t=="vertices"))require(obj->pos.empty());
        else if(p=="vertices" && t=="vertex"){require(++points<=maxPoints,limit);mask=0;}
        else if(p=="vertex" && t=="coordinates")require(!mask);
        else if(p=="mesh" && t=="volume"){require(!obj->pos.empty());volumeStart=faces;}
        else if(p=="volume" && t=="triangle"){require(++faces<=maxTriangles,limit);mask=0;}
        else {
            require(p=="coordinates"||p=="triangle"||p=="instance",unsupported);
            const S keys[][3]={{"x","y","z"},{"v1","v2","v3"},{"deltax","deltay","deltaz"}};
            auto& row=keys[p=="coordinates"?0:p=="triangle"?1:2];
            for(axis=0;axis<3 && row[axis]!=t;axis++){}
            require(axis<3,unsupported);
            require(!(mask&(1u<<axis)));mask|=1u<<axis;
            scalar=true;text.clear();
        }
        stack.emplace_back(t);
    }
    void end(S t){
        if(scalar){
            S p=stack[stack.size()-2];
            if(p=="triangle"){
                face[axis]=number<unsigned>(text);
                require(face[axis]<obj->pos.size(),Problem::Index);
            }else (p=="instance"?refs.back().delta:point)[axis]=number<double>(text)*mm;
            scalar=false;
        }else if(t=="vertex"){require(mask==7);obj->pos.push_back(point);}
        else if(t=="triangle"){require(mask==7);obj->faces.push_back(face);}
        else if(t=="volume")require(faces>volumeStart);
        else if(t=="mesh" || t=="object")require(!obj->faces.empty());
        else if(t=="vertices")require(!obj->pos.empty());
        stack.pop_back();
    }
    template<class F>void guard(F f) noexcept{
        if(failure)return;
        try{f();}catch(...){failure=std::current_exception();XML_StopParser(parser,XML_FALSE);}
    }
    Data read(S xml){
        std::unique_ptr<XML_ParserStruct,decltype(&XML_ParserFree)> ptr(XML_ParserCreate(nullptr),XML_ParserFree);
        parser=ptr.get();require(parser,limit);
        XML_SetUserData(parser,this);
        XML_SetStartDoctypeDeclHandler(parser,[](void* u,const char*,const char*,const char*,int){
            XML_StopParser(static_cast<Reader*>(u)->parser,XML_FALSE);
        });
        XML_SetProcessingInstructionHandler(parser,[](void* u,const char*,const char*){
            XML_StopParser(static_cast<Reader*>(u)->parser,XML_FALSE);
        });
        XML_SetElementHandler(parser,[](void* u,const char* t,Attr a){
            auto r=static_cast<Reader*>(u);r->guard([&]{r->start(t,a);});
        },[](void* u,const char* t){
            auto r=static_cast<Reader*>(u);r->guard([&]{r->end(t);});
        });
        XML_SetCharacterDataHandler(parser,[](void* u,const char* s,int n){
            auto r=static_cast<Reader*>(u);r->guard([&]{
                if(r->scalar){require(r->text.size()+n<=96,limit);r->text.append(s,n);}
                else if(r->stack.empty() || r->stack.back()!="metadata")
                    require(S(s,n).find_first_not_of(" \t\r\n")==S::npos);
            });
        });
        auto ok=XML_Parse(parser,xml.data(),int(xml.size()),1);
        if(failure)std::rethrow_exception(failure);
        require(ok==XML_STATUS_OK && !objects.empty());
        if(!grouped)for(auto& o:objects)refs.push_back({o.first});
        Data d;d.format="AMF (mm)";
        size_t budget=0;
        for(auto& ref:refs){
            auto it=objects.find(ref.id);require(it!=objects.end(),Problem::Index);
            auto& o=it->second;o.used=true;
            unsigned base=unsigned(d.vertices.size());
            require(base+o.pos.size()<=maxPoints && d.faces+o.faces.size()<=maxTriangles,limit);
            for(auto v:o.pos){
                for(int i=0;i<3;i++)v[i]+=ref.delta[i];
                d.add({v},0);
            }
            for(auto f:o.faces){
                for(auto& index:f)index+=base;
                polygon(d,f.data(),3,budget,0);++d.faces;
            }
        }
        for(auto& o:objects)require(o.second.used,unsupported);
        return d;
    }
};
}
Data amf(std::istream& in){
    std::string bytes;
    char buf[16384];
    do{
        in.read(buf,sizeof buf);
        require(bytes.size()+in.gcount()<=cap,limit);
        bytes.append(buf,in.gcount());
    }while(in);
    require(in.eof() && !in.bad());
    if(bytes.compare(0,2,"PK")==0)bytes=unpack(bytes);
    return Reader{}.read(bytes);
}
}
#endif
