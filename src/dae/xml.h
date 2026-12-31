#pragma once
#include "import.h"
#include <expat.h>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <charconv>
#include <map>
#include <cmath>

namespace dae {
using S=std::string_view;
namespace fs=std::filesystem;
constexpr auto unsupported=Issue::Unsupported,limit=Issue::Limit,unsafe=Issue::Unsafe;
inline void check(bool ok,Issue e=Issue::Invalid){if(!ok)throw Failure(e);}
inline S trim(S s) {
    auto first=s.find_first_not_of(" \r\n\t");
    if(first==s.npos)return {};
    return s.substr(first,s.find_last_not_of(" \r\n\t")-first+1);
}
template<class T>T number(S s) {
    s=trim(s);
    if(s.substr(0,1)=="+"){s.remove_prefix(1);check(s.substr(0,1)!="-");}
    check(!s.empty());
    T x{};
    auto end=s.data()+s.size();
    auto r=std::from_chars(s.data(),end,x);
    check(r.ec==std::errc{} && r.ptr==end && std::isfinite(x));
    return x;
}
struct Node {
    std::string tag,text;
    size_t* visits=nullptr;
    std::map<std::string,std::string> attrs;
    std::vector<std::unique_ptr<Node>> children;
    explicit Node(std::string name):tag(std::move(name)){}
    std::string get(const char* key,const char* fallback="") const {
        auto i=attrs.find(key);return i==attrs.end()?fallback:i->second;
    }
    Node* find(S name) const {
        if(visits) {
            check(children.size()<=*visits,limit);
            *visits-=children.size();
        }
        Node* match=nullptr;
        for(auto& c:children)if(c->tag==name){check(!match);match=c.get();}
        return match;
    }
    Node& one(S name)const {auto p=find(name);check(p);return *p;}
};
struct XML {
    XML_Parser parser{};
    Node doc{"document"};
    std::vector<Node*> stack{&doc};
    std::map<std::string,Node*> ids;
    size_t count=0,work=0,visits=8000000,textBudget=128u<<20;
    std::exception_ptr error;
    void charge(size_t n) {work+=n;check(work<=24000000,limit);}
    template<class T>std::vector<T> values(S s,size_t max) {
        check(s.size()<=textBudget,limit);
        textBudget-=s.size();
        std::vector<T> v;
        s=trim(s);
        while(!s.empty()) {
            check(v.size()<max,limit);
            auto end=s.find_first_of(" \n\t\r");
            v.push_back(number<T>(s.substr(0,end)));
            if(end==s.npos)break;
            s.remove_prefix(end);
            auto i=s.find_first_not_of(" \n\t\r");
            check(i!=s.npos);s.remove_prefix(i);
        }
        charge(v.size());
        return v;
    }
    Node& ref(S url,S kind) {
        check(url.size()>1 && url.front()=='#',unsafe);
        auto it=ids.find(std::string(url.substr(1)));
        check(it!=ids.end() && it->second->tag==kind);
        return *it->second;
    }
    void start(S name,const char** a) {
        constexpr S prefix="http://www.collada.org/2005/11/COLLADASchema|";
        check(name.substr(0,prefix.size())==prefix,unsupported);
        name.remove_prefix(prefix.size());
        check(++count<=60000 && stack.size()<=48 && name.size()<=80,limit);
        check(name!="script" && name!="instance_node" && name!="instance_controller" &&
              name!="animation" && name!="skin" && name!="morph" && name!="controller",unsupported);
        auto node=std::make_unique<Node>(std::string(name));
        node->visits=&visits;
        for(int i=0;a[i];i+=2) {
            S key=a[i],val=a[i+1];
            check(i<48 && key.size()<=128 && val.size()<=512,limit);
            check(key!="http://www.w3.org/XML/1998/namespace|base",unsafe);
            if(key=="url" || key=="href")check(val.substr(0,1)=="#",unsafe);
            node->attrs.emplace(key,val);
        }
        auto id=node->get("id");
        if(!id.empty())check(ids.emplace(id,node.get()).second);
        auto parent=stack.back();
        stack.push_back(node.get());
        parent->children.push_back(std::move(node));
    }
    template<class F>void invoke(F f) noexcept {
        if(error)return;
        try {f();}catch(...){error=std::current_exception();XML_StopParser(parser,XML_FALSE);}
    }
    void parse(const fs::path& path) {
        check(fs::is_regular_file(path));
        auto bytes=fs::file_size(path);
        check(bytes && bytes<=32u<<20,limit);
        std::ifstream in(path,std::ios::binary);
        parser=XML_ParserCreateNS(nullptr,'|');check(parser,limit);
        std::unique_ptr<XML_ParserStruct,decltype(&XML_ParserFree)> guard(parser,XML_ParserFree);
        XML_SetUserData(parser,this);
        XML_SetElementHandler(parser,[](void* p,const char* n,const char** a){
            auto x=static_cast<XML*>(p);x->invoke([&]{x->start(n,a);});
        },[](void* p,const char*){auto x=static_cast<XML*>(p);if(!x->error)x->stack.pop_back();});
        XML_SetCharacterDataHandler(parser,[](void* p,const char* str,int n){
            auto x=static_cast<XML*>(p);x->invoke([&]{x->stack.back()->text.append(str,n);});
        });
        XML_SetStartDoctypeDeclHandler(parser,[](void* p,const char*,const char*,const char*,int){
            XML_StopParser(static_cast<XML*>(p)->parser,XML_FALSE);
        });
        XML_SetProcessingInstructionHandler(parser,[](void* p,const char*,const char*){
            XML_StopParser(static_cast<XML*>(p)->parser,XML_FALSE);
        });
        char buffer[65536];
        while(bytes) {
            int n=int(std::min<uintmax_t>(bytes,sizeof buffer));bytes-=n;
            check(bool(in.read(buffer,n)));
            auto ok=XML_Parse(parser,buffer,n,!bytes);
            if(error)std::rethrow_exception(error);
            check(ok==XML_STATUS_OK);
        }
    }
};
}
