#include "internal.h"
#include <expat.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
namespace svg {
Matrix Matrix::operator*(Matrix m) const {
    auto p=(*this)({m.x,m.y});
    Matrix r{a*m.a+c*m.b,b*m.a+d*m.b,a*m.c+c*m.d,b*m.c+d*m.d,p.x,p.y};
    double largest=std::max({std::abs(r.a),std::abs(r.b),std::abs(r.c),std::abs(r.d)});
    require(largest<=1e5 && std::abs(r.x)<=1e7 && std::abs(r.y)<=1e7,Issue::Limit);
    require(std::abs(r.a*r.d-r.b*r.c)>1e-12,Issue::Size);
    return r;
}
namespace {
using Attr=std::map<Text,Text>;
Text take(Attr& a,Text key,Text fallback={}) {
    auto it=a.find(key);
    if(it==a.end()) return fallback;
    auto value=trim(it->second);a.erase(it);require(!value.empty());return value;
}
double scalar(Text s,bool units=false) {
    Numbers n{s};
    double x=n.get();
    if(n.s.empty() || (units && n.s=="px")) return x;
    require(units,Issue::Unsupported);
    if(n.s=="mm") return x/mm;
    if(n.s=="cm") return x*10/mm;
    if(n.s=="in") return x*96;
    if(n.s=="pt") return x*96/72;
    if(n.s=="pc") return x*16;
    if(n.s=="Q"||n.s=="q") return x*.25/mm;
    throw Error(Issue::Unsupported);
}
double length(Attr& a,Text key,Text fallback="0") {return scalar(take(a,key,fallback),true);}
Matrix translate(double x,double y) {return {1,0,0,1,x,y};}
Matrix transform(Text s) {
    Matrix m;
    for(int i=0;!s.empty();++i) {
        require(i<32,Issue::Limit);
        auto l=s.find('('),r=s.find(')');
        require(l<r && r!=s.npos);
        auto name=trim(s.substr(0,l));
        Numbers n{s.substr(l+1,r-l-1)};
        double x=n.get();
        Matrix t;
        if(name=="matrix") t={x,n.get(),n.get(),n.get(),n.get(),n.get()};
        else if(name=="translate") t=translate(x,n.more()?n.get():0);
        else if(name=="scale") t={x,0,0,n.more()?n.get():x};
        else if(name=="rotate") {
            double c=std::cos(x*pi/180),v=std::sin(x*pi/180);
            t={c,v,-v,c};
            if(n.more()) {
                double a=n.get(),b=n.get();
                t=translate(a,b)*t*translate(-a,-b);
            }
        } else if(name=="skewX") t.c=std::tan(x*pi/180);
        else if(name=="skewY") t.b=std::tan(x*pi/180);
        else throw Error(Issue::Unsupported);
        require(!n.more());
        m=m*t;
        s=trim(s.substr(r+1));
        if(!s.empty() && s.front()==',') {s=trim(s.substr(1));require(!s.empty());}
    }
    return m;
}
void viewport(Document& doc,Attr& a) {
    auto view=take(a,"viewBox");
    double x=0,y=0,w=0,h=0;
    if(!view.empty()) {
        Numbers n{view};x=n.get();y=n.get();w=n.get();h=n.get();
        require(!n.more() && w>0 && h>0,Issue::Size);
    }
    auto width=take(a,"width"),height=take(a,"height");
    doc.inferred=width.empty()||height.empty();
    require(!doc.inferred || !view.empty(),Issue::Size);
    doc.width=width.empty()?w:scalar(width,true);
    doc.height=height.empty()?h:scalar(height,true);
    if(width.empty() && !height.empty()) doc.width=w*doc.height/h;
    if(height.empty() && !width.empty()) doc.height=h*doc.width/w;
    for(double value:{doc.width,doc.height}) require(value>=.1 && value<=100000,Issue::Size);
    auto mode=take(a,"preserveAspectRatio","xMidYMid meet");
    require(mode=="none" || mode=="xMidYMid" || mode=="xMidYMid meet" || mode=="xMidYMid slice",Issue::Unsupported);
    if(view.empty()) return;
    double sx=doc.width/w,sy=doc.height/h;
    if(mode!="none") sx=sy=mode=="xMidYMid slice"?std::max(sx,sy):std::min(sx,sy);
    doc.page=Matrix{sx,0,0,sy,(doc.width-w*sx)/2,(doc.height-h*sy)/2}*translate(-x,-y);
}
int color(Text s) {
    static const std::map<Text,int> names={{"none",-1},{"black",0},{"white",0xffffff},{"red",0xff0000},
        {"green",0x008000},{"blue",255},{"gray",0x808080},{"grey",0x808080},{"yellow",0xffff00},
        {"orange",0xffa500},{"purple",0x800080},{"cyan",0xffff},{"magenta",0xff00ff},{"lime",0xff00},
        {"navy",128},{"teal",0x8080},{"silver",0xc0c0c0}};
    auto it=names.find(s);
    if(it!=names.end()) return it->second;
    if(s.front()=='#' && (s.size()==4 || s.size()==7)) {
        unsigned v;
        auto end=s.data()+s.size();
        auto res=std::from_chars(s.data()+1,end,v,16);
        require(res.ec==std::errc{} && res.ptr==end);
        if(s.size()==4) v=((v&0xf00)<<8 | (v&0xf0)<<4 | (v&15))*17;
        return int(v);
    }
    if(s.substr(0,4)=="rgb(" && s.back()==')') {
        Numbers n{s.substr(4,s.size()-5)};
        int v=0;
        for(int k=0;k<3;++k) {
            double c=n.get();require(c>=0 && c<=255 && c==std::floor(c));
            v=v*256+int(c);
        }
        require(!n.more());return v;
    }
    throw Error(Issue::Unsupported);
}
void style(Style& st,Text key,Text v) {
    require(!v.empty());
    if(key=="fill"||key=="stroke") (key=="fill"?st.fill:st.stroke).rgb=color(v);
    else if(key=="stroke-width") {st.width=scalar(v,true);require(st.width>=0,Issue::Size);}
    else if(key=="stroke-miterlimit") {st.miter=scalar(v);require(st.miter>=1 && st.miter<=100,Issue::Limit);}
    else if(key=="fill-rule") {require(v=="evenodd"||v=="nonzero",Issue::Unsupported);st.evenOdd=v=="evenodd";}
    else if(key=="stroke-linecap") {
        require(v=="round"||v=="butt"||v=="square",Issue::Unsupported);
        st.cap=v=="butt"?0:v=="round"?1:2;
    } else if(key=="stroke-linejoin") {
        require(v=="round"||v=="miter"||v=="bevel",Issue::Unsupported);
        st.join=v=="miter"?0:v=="round"?1:2;
    } else if(key=="fill-opacity"||key=="stroke-opacity") {
        double a=scalar(v);require(a>=0 && a<=1);
        (key=="fill-opacity"?st.fill:st.stroke).alpha=a;
    } else throw Error(Issue::Unsupported);
}
void geometry(Path& p,Text tag,Attr& a) {
    if(tag=="path") p.read(take(a,"d"));
    else if(tag=="polyline" || tag=="polygon") {
        Numbers n{take(a,"points")};
        p.push('M',{n.get(),n.get()});
        while(n.more()) p.push('L',{n.get(),n.get()});
        require(p.shape.path.size()>=(tag=="polygon"?3u:2u));
        if(tag=="polygon") p.push('Z');
    } else if(tag=="line") {
        p.push('M',{length(a,"x1"),length(a,"y1")});
        p.push('L',{length(a,"x2"),length(a,"y2")});
    } else if(tag=="circle" || tag=="ellipse") {
        double x=length(a,"cx"),y=length(a,"cy");
        double r=length(a,tag=="circle"?"r":"rx"),s=tag=="circle"?r:length(a,"ry");
        require(r>0 && s>0,Issue::Size);
        p.push('M',{x+r,y});
        p.arc(r,s,0,false,true,{x-r,y});
        p.arc(r,s,0,false,true,{x+r,y});
        p.push('Z');
    } else if(tag=="rect") {
        double x=length(a,"x"),y=length(a,"y"),w=length(a,"width"),h=length(a,"height");
        auto rx=take(a,"rx"),ry=take(a,"ry");
        double r=rx.empty()?(ry.empty()?0:scalar(ry,true)):scalar(rx,true),s=ry.empty()?r:scalar(ry,true);
        require(w>0 && h>0 && r>=0 && s>=0,Issue::Size);
        r=std::min(r,w/2);s=std::min(s,h/2);
        if(!r||!s) r=s=0;
        p.push('M',{x+r,y});
        p.push('L',{x+w-r,y});p.arc(r,s,0,false,true,{x+w,y+s});
        p.push('L',{x+w,y+h-s});p.arc(r,s,0,false,true,{x+w-r,y+h});
        p.push('L',{x+r,y+h});p.arc(r,s,0,false,true,{x,y+h-s});
        p.push('L',{x,y+s});p.arc(r,s,0,false,true,{x+r,y});
        p.push('Z');
    } else throw Error(Issue::Unsupported);
}
constexpr size_t limit=2*1024*1024;
struct Reader {
    XML_Parser parser{};
    Document doc;
    std::vector<Style> stack;
    bool leaf=false;
    unsigned elements=0;
    Issue error=Issue::Syntax;
    void stop(Issue why) {error=why;XML_StopParser(parser,XML_FALSE);}
    void element(Text tag,const char** attrs) {
        require(!leaf,Issue::Unsupported);
        require(++elements<=3000 && stack.size()<32,Issue::Limit);
        require(tag!="script" && tag!="image" && tag!="use" && tag!="foreignObject",Issue::Unsafe);
        Attr a;
        for(int i=0;attrs[i];i+=2) {
            require(i<96,Issue::Limit);
            Text key=attrs[i],v=attrs[i+1];
            require(key.substr(0,2)!="on" && key.find("href")==key.npos && v.find("url(")==v.npos,Issue::Unsafe);
            require(v.size()<=(key=="d"||key=="points"?262144u:4096u),Issue::Limit);
            a.emplace(key,v);
        }
        take(a,"id");
        Style st;
        if(stack.empty()) {
            require(tag=="svg");
            constexpr Text ns="http://www.w3.org/2000/svg";
            require(take(a,"xmlns",ns)==ns,Issue::Unsupported);
            take(a,"version");
            viewport(doc,a);
            st.matrix=doc.page;
        } else {
            require(tag!="svg",Issue::Unsupported);
            st=stack.back();
            st.matrix=st.matrix*transform(take(a,"transform"));
        }
        auto css=take(a,"style");
        if(tag=="g") ++doc.groups;
        else if(tag!="svg") {
            leaf=true;
            if(tag=="path") ++doc.paths;
            doc.shapes.emplace_back();
            Path path{doc.shapes.back(),doc.commands};
            geometry(path,tag,a);
        }
        for(auto& pair:a) style(st,pair.first,trim(pair.second));
        while(!css.empty()) {
            auto pos=css.find(';');
            auto declaration=css.substr(0,pos);
            auto colon=declaration.find(':');
            require(colon!=css.npos,Issue::Unsupported);
            style(st,trim(declaration.substr(0,colon)),trim(declaration.substr(colon+1)));
            css=pos==css.npos?Text{}:trim(css.substr(pos+1));
        }
        if(leaf) doc.shapes.back().style=st;
        stack.push_back(st);
    }
    static void XMLCALL start(void* ctx,const char* name,const char** attrs) {
        auto& self=*static_cast<Reader*>(ctx);
        try {self.element(name,attrs);}
        catch(const Error& e){self.stop(e.issue);}
        catch(...){self.stop(Issue::Limit);}
    }
    static void XMLCALL end(void* ctx,const char*) {
        auto& self=*static_cast<Reader*>(ctx);
        if(!self.stack.empty()) self.stack.pop_back();
        self.leaf=false;
    }
    static void XMLCALL text(void* ctx,const char* s,int len) {
        if(!trim(Text(s,len)).empty()) static_cast<Reader*>(ctx)->stop(Issue::Unsupported);
    }
    static void XMLCALL instruction(void* ctx,const char*,const char*) {
        static_cast<Reader*>(ctx)->stop(Issue::Unsafe);
    }
    static void XMLCALL doctype(void* ctx,const char*,const char*,const char*,int) {
        static_cast<Reader*>(ctx)->stop(Issue::Unsafe);
    }
};
}
Document parse(const std::string& input) {
    require(input.size()<=limit,Issue::Limit);
    require(input.find('\0')==input.npos && input.find('&')==input.npos,Issue::Unsafe);
    Reader r;
    r.parser=XML_ParserCreate("UTF-8");
    require(r.parser,Issue::Limit);
    std::unique_ptr<XML_ParserStruct,decltype(&XML_ParserFree)> guard(r.parser,XML_ParserFree);
    XML_SetUserData(r.parser,&r);
    XML_SetElementHandler(r.parser,Reader::start,Reader::end);
    XML_SetCharacterDataHandler(r.parser,Reader::text);
    XML_SetStartDoctypeDeclHandler(r.parser,Reader::doctype);
    XML_SetProcessingInstructionHandler(r.parser,Reader::instruction);
    if(XML_Parse(r.parser,input.data(),int(input.size()),XML_TRUE)!=XML_STATUS_OK)
#if XML_MAJOR_VERSION > 2 || (XML_MAJOR_VERSION == 2 && XML_MINOR_VERSION >= 9)
        throw Error(r.error,int(XML_GetCurrentLineNumber64(r.parser)));
#else
        throw Error(r.error,int(XML_GetCurrentLineNumber(r.parser)));
#endif
    require(!r.doc.shapes.empty(),Issue::Empty);
    bounds(r.doc);
    return std::move(r.doc);
}
Document load(const std::string& file) {
    auto p=std::filesystem::u8path(file);
    require(std::filesystem::is_regular_file(p));
    std::ifstream in(p,std::ios::binary|std::ios::ate);
    auto len=in.tellg();
    require(len>0 && len<=std::streamoff(limit),Issue::Limit);
    std::string s(size_t(len),' ');
    in.seekg(0);
    require(bool(in.read(s.data(),s.size())));
    return parse(s);
}
}
