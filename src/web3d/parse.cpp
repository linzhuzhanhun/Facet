#include "tree.h"
#include <charconv>
#include <cctype>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string_view>
#ifdef FACET_EXPAT
#include <expat.h>
#endif

namespace web3d {
using Token=std::string_view;
static std::string slot(Token t) {
    if(t=="Group"||t=="Shape"||t=="Transform") return "children";
    if(t=="Appearance") return "appearance";
    if(t=="Material") return "material";
    if(t=="IndexedFaceSet" || t=="Box" || t=="Cylinder" || t=="Sphere" || t=="Cone") return "geometry";
    if(t=="Coordinate") return "coord";
    if(t=="Normal") return "normal";
    if(t=="TextureCoordinate") return "texCoord";
    if(t=="Color") return "color";
    return "";
}
Node* Tree::make(std::string type) {
    check(arena.size()<20000,Issue::Limit);
    auto& n=arena.emplace_back(std::make_unique<Node>());
    n->type=std::move(type);
    return n.get();
}
static void identifier(const std::string& s) {
    check(!s.empty() && s.size()<=128 && (std::isalpha((unsigned char)s.front())||s.front()=='_'),Issue::Reference);
    for(unsigned char c:s) check(std::isalnum(c)||c=='_'||c=='-',Issue::Reference);
}
void Tree::attach(Node& p,Node& n) {
    const Node* target=&n;
    if(!n.use.empty()) {
        identifier(n.use);
        auto it=defs.find(n.use);
        check(it!=defs.end() && n.children.empty() && n.fields.empty() && n.id.empty(),Issue::Reference);
        target=it->second;
        check(n.type.empty() || n.type==target->type,Issue::Reference);
    }
    auto& t=target->type;
    auto k=slot(t);
    check(n.slot.empty() || n.slot==k,Issue::Unsupported);
    bool ok=false;
    if(p.type=="Root") ok=t=="X3D" || k=="children";
    if(p.type=="X3D") ok=t=="Scene" || (t=="head" && p.children.empty());
    if(p.type=="head") ok=t=="unit";
    if(p.type=="Scene" || p.type=="Group" || p.type=="Transform") ok=k=="children";
    if(p.type=="Shape") ok=k=="geometry" || k=="appearance";
    if(p.type=="Appearance") ok=k=="material";
    if(p.type=="IndexedFaceSet") ok=k=="coord" || k=="color" || k=="texCoord" || k=="normal";
    check(ok,Issue::Unsupported);
    if(k=="geometry") for(auto other:p.children) check(slot(other->type)!="geometry");
    if(k!="children" && t!="unit") check(!p.child(t));
    if(!n.id.empty()) {
        identifier(n.id);
        check(!k.empty() && defs.size()<4096 && defs.emplace(n.id,&n).second,Issue::Reference);
    }
    p.children.push_back(target);
}
// Positive = fixed length, zero = boolean, negative = list tuple width.
static int arity(Token t,Token key) {
    if(t=="Transform") {
        if(key=="rotation"||key=="scaleOrientation") return 4;
        if(key=="translation"||key=="center"||key=="scale") return 3;
    }
    if(t=="Box" && key=="size") return 3;
    if((t=="Box" || t=="Cylinder" || t=="Sphere" || t=="Cone") && key=="solid") return 0;
    if(t=="Sphere" && key=="radius") return 1;
    if(t=="Cone") {
        if(key=="bottomRadius" || key=="height") return 1;
        if(key=="side" || key=="bottom") return 0;
    }
    if(t=="Cylinder") {
        if(key=="height" || key=="radius") return 1;
        if(key=="side" || key=="top" || key=="bottom") return 0;
    }
    if(t=="Material" && key=="diffuseColor") return 3;
    if(t=="IndexedFaceSet") {
        if(key=="coordIndex"||key=="normalIndex"||key=="texCoordIndex"||key=="colorIndex") return -1;
        if(key=="normalPerVertex"||key=="colorPerVertex"||key=="solid"||key=="ccw"||key=="convex") return 0;
    }
    if((t=="Coordinate"&&key=="point")||(t=="Normal"&&key=="vector")||(t=="Color"&&key=="color")) return -3;
    if(t=="TextureCoordinate"&&key=="point") return -2;
    throw Error(Issue::Unsupported);
}
void Tree::field(Node& n,const std::string& k,Values data) {
    int width=arity(n.type,k);
    check(width<0?data.size()%(-width)==0:data.size()==size_t(std::max(1,width)));
    if(width==-1) for(double x:data) check(x>=-1 && x<=1000000 && x==std::trunc(x),Issue::Index);
    if(n.type=="Color"||n.type=="Material") for(double x:data) check(x>=0 && x<=1);
    check(n.fields.emplace(k,std::move(data)).second);
}
struct Lexer {
    Token rest;
    bool vrml;
    Token pop() {
        while(!rest.empty()) {
            if(std::isspace((unsigned char)rest.front()) || rest.front()==',') rest.remove_prefix(1);
            else if(vrml && rest.front()=='#') rest=rest.substr(std::min(rest.size(),rest.find_first_of("\r\n")));
            else break;
        }
        if(rest.empty()) return {};
        size_t n=std::min(rest.size(),rest.find_first_of(" \t\n\r,{}[]#"));
        if(!n) n=1;
        check(n<=128,Issue::Limit);
        auto s=rest.substr(0,n);
        rest.remove_prefix(n);
        return s;
    }
    Token peek() {auto copy=*this;return copy.pop();}
    double number(Tree& t,int width) {
        auto s=pop();
        check(!s.empty());
        check(++t.numbers<=3000000,Issue::Limit);
        if(!width) {
            if(s=="TRUE"||(!vrml && s=="true")) return 1;
            check(s=="FALSE"||(!vrml && s=="false"));
            return 0;
        }
        if(s.front()=='+') {s.remove_prefix(1);check(!s.empty()&&s.front()!='-');}
        if(width==-1) check(s.find_first_not_of("-0123456789")==Token::npos);
        double v=0;
        auto end=s.data()+s.size();
        auto r=std::from_chars(s.data(),end,v);
        check(r.ec==std::errc{} && r.ptr==end && std::isfinite(v));
        return v;
    }
    void field(Tree& t,Node& n,const std::string& k) {
        int w=arity(n.type,k);
        Values data;
        if(vrml && w<0 && peek()=="[") {
            pop();
            while(peek()!="]") data.push_back(number(t,w));
            pop();
        } else if(vrml) {
            for(int j=0;j<std::max(1,std::abs(w));++j) data.push_back(number(t,w));
        } else while(!peek().empty()) data.push_back(number(t,w));
        t.field(n,k,std::move(data));
    }
    void node(Tree& tree,Node& parent,std::string key,int depth) {
        check(depth<=64,Issue::Limit);
        auto name=pop();
        if(name=="USE") {
            auto n=tree.make("");
            n->use=pop(); n->slot=key;
            tree.attach(parent,*n);
            return;
        }
        std::string id;
        if(name=="DEF") {id=pop();identifier(id);name=pop();}
        check(!slot(name).empty() && slot(name)==key,Issue::Unsupported);
        auto n=tree.make(std::string(name));n->id=id;
        check(pop()=="{");
        std::set<std::string> seen;
        while(peek()!="}") {
            std::string k(pop());
            check(!k.empty() && seen.insert(k).second);
            if(k=="children") check(name=="Group" || name=="Transform",Issue::Unsupported);
            if(k=="children" && peek()=="[") {
                pop();
                while(peek()!="]") node(tree,*n,k,depth+1);
                pop();
            } else if(k=="children"||k=="appearance"||k=="material"||k=="geometry"||
                     k=="coord"||k=="normal"||k=="texCoord"||(k=="color" && name=="IndexedFaceSet"))
                node(tree,*n,k,depth+1);
            else field(tree,*n,k);
        }
        pop();
        tree.attach(parent,*n);
    }
};
#ifdef FACET_EXPAT
struct Xml {
    Tree& tree;
    std::vector<Node*> stack;
    XML_Parser parser=XML_ParserCreate("UTF-8");
    std::exception_ptr error;
    std::set<std::string> units;
    ~Xml(){if(parser) XML_ParserFree(parser);}
    template<class Fn> void protect(Fn fn) noexcept {
        if(error) return;
        try {fn();} catch(...) {error=std::current_exception();XML_StopParser(parser,XML_FALSE);}
    }
    void start(const char* tag,const char** attrs) {
        check(stack.size()<=64,Issue::Limit);
        auto n=tree.make(tag);
        stack.push_back(n);
        std::string category;
        double factor=0;
        for(;*attrs;attrs+=2) {
            std::string k=attrs[0];
            Token v=attrs[1];
            if(k=="DEF"||k=="USE") {
                check(v.size()<=128,Issue::Limit);
                identifier(std::string(v));
                (k=="DEF"?n->id:n->use)=v;
            } else if(k=="containerField") {check(!v.empty());n->slot=v;}
            else if(n->type=="X3D" && (k=="version"||k=="profile")) {
                if(k=="version") check(v=="3.0"||v=="3.1"||v=="3.2"||v=="3.3"||v=="4.0",Issue::Unsupported);
            } else if(n->type=="unit") {
                if(k=="category") category=v;
                else if(k=="conversionFactor") {Lexer l{v,false};factor=l.number(tree,1);check(l.pop().empty());}
                else check(k=="name",Issue::Unsupported);
            } else Lexer{v,false}.field(tree,*n,k);
        }
        if(n->type=="unit") {
            check(factor>0 && factor<=1e12 && units.insert(category).second);
            if(category=="length") tree.meters=factor;
            else if(category=="angle") tree.angle=factor;
            else throw Error(Issue::Unsupported);
        }
    }
    void parse(Token s) {
        check(parser!=nullptr,Issue::Limit);
        check(s.find('&')==Token::npos && s.find("<!DOCTYPE")==Token::npos && s.find("<!ENTITY")==Token::npos,Issue::Unsupported);
        XML_SetUserData(parser,this);
        XML_SetStartDoctypeDeclHandler(parser,[](void* p,const char*,const char*,const char*,int){
            XML_StopParser(static_cast<Xml*>(p)->parser,XML_FALSE);
        });
        XML_SetProcessingInstructionHandler(parser,[](void* p,const char*,const char*){
            XML_StopParser(static_cast<Xml*>(p)->parser,XML_FALSE);
        });
        XML_SetCharacterDataHandler(parser,[](void* p,const char* s,int size){
            for(int i=0;i<size;++i) if(!std::isspace((unsigned char)s[i])) {
                XML_StopParser(static_cast<Xml*>(p)->parser,XML_FALSE);break;
            }
        });
        XML_SetElementHandler(parser,[](void* p,const char* name,const char** a){
            auto& x=*static_cast<Xml*>(p);x.protect([&]{x.start(name,a);});
        },[](void* p,const char*){
            auto& x=*static_cast<Xml*>(p);
            x.protect([&]{auto n=x.stack.back();x.stack.pop_back();x.tree.attach(*x.stack.back(),*n);});
        });
        auto ok=XML_Parse(parser,s.data(),int(s.size()),XML_TRUE);
        if(error) std::rethrow_exception(error);
        check(ok==XML_STATUS_OK && stack.size()==1);
    }
};
#endif
Model parse(std::string text,bool xml) {
    check(text.size()<=16u<<20,Issue::Limit);
    check(text.find('\0')==std::string::npos);
    Tree t;
    auto root=t.make("Root");
    Token s=text;
    if(s.substr(0,3)=="\xef\xbb\xbf") s.remove_prefix(3);
    if(xml) {
#ifdef FACET_EXPAT
        Xml x{t,{root}};
        x.parse(s);
        check(root->children.size()==1 && root->child("X3D") && root->child("X3D")->child("Scene"));
#else
        throw Error(Issue::XmlDisabled);
#endif
    } else {
        auto header=s.substr(0,s.find_first_of("\r\n"));
        constexpr Token prefix="#VRML V2.0 utf8";
        check(header.substr(0,prefix.size())==prefix &&
              (header.size()==prefix.size() || std::isspace((unsigned char)header[prefix.size()])),Issue::Unsupported);
        Lexer l{s,true};
        while(!l.peek().empty()) l.node(t,*root,"children",1);
    }
    return evaluate(t,*root,xml);
}
Model load(const std::string& path,bool xml) {
    auto p=std::filesystem::u8path(path);
    check(std::filesystem::is_regular_file(p));
    std::ifstream file(p,std::ios::binary|std::ios::ate);
    auto len=file.tellg();
    check(len>0 && len<=16*1024*1024,Issue::Limit);
    std::string s(size_t(len),' ');
    file.seekg(0);
    check(bool(file.read(s.data(),s.size())));
    return parse(std::move(s),xml);
}
}
