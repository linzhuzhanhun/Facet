#include "board.h"
#include <charconv>
#include <string_view>

namespace pcb {
namespace {
using namespace dxf;
using S=std::string_view;
void check(bool ok){if(!ok)throw Failure(0,"pcb");}
struct Node {
    S word;
    int line;
    std::vector<Node> children;
    bool list=false;
    S arg(size_t i)const{
        check(i<children.size()&&!children[i].list);
        return children[i].word;
    }
    const Node* find(S key)const{
        const Node* result=nullptr;
        for(auto& n:children)if(n.list&&n.word==key){check(!result);result=&n;}
        return result;
    }
    const Node& get(S key)const{auto n=find(key);check(n);return *n;}
    double num(size_t i,double limit=100000)const{
        S v=arg(i);double x=0;
        auto end=v.data()+v.size();
        auto r=std::from_chars(v.data(),end,x);
        check(r.ec==std::errc{}&&r.ptr==end&&std::isfinite(x)&&std::abs(x)<=limit);
        return x;
    }
    Point xy()const{return {num(0),-num(1)};} // CAD viewport is Y-up
    double angle()const{return children.size()>2?num(2)*0.017453292519943295:0;}
};
struct Lexer {
    S s;
    int line=1,count=0;
    void ws(){
        while(!s.empty()&&S(" \n\r\t").find(s.front())!=S::npos){
            line+=s.front()=='\n';s.remove_prefix(1);
        }
    }
    S token(){
        check(!s.empty());
        if(s.front()=='"'){
            s.remove_prefix(1);
            size_t i=0;
            while(i<s.size()&&s[i]!='"'){
                if(s[i]=='\\')++i;
                check(i<s.size()&&s[i]!='\n');++i;
            }
            check(i<s.size()&&i<=65536);
            auto v=s.substr(0,i);s.remove_prefix(i+1);return v;
        }
        size_t n=s.find_first_of("()\" \t\r\n");
        check(n&&n<=65536);
        auto v=s.substr(0,n);s.remove_prefix(n);return v;
    }
    Node read(int depth){
        check(depth<=48&&++count<=600000&&!s.empty());
        Node n{{},line,{}};
        if(s.front()!='('){n.word=token();return n;}
        n.list=true;s.remove_prefix(1);ws();n.word=token();
        for(;;){
            ws();check(!s.empty());
            if(s.front()==')'){s.remove_prefix(1);return n;}
            n.children.push_back(read(depth+1));
        }
    }
};
constexpr double pi=3.141592653589793;
Point rot(Point p,double a){return {p.x*cos(a)-p.y*sin(a),p.x*sin(a)+p.y*cos(a)};}
struct Board {
    Drawing d;
    int layer(S name){
        for(int i=0;i<int(d.layers.size());++i)if(d.layers[i].name==name)return i;
        return -1;
    }
    void skip(const Node& n){
        if(++d.skipped<=128)d.warnings.push_back(std::to_string(n.line)+"  "+std::string(n.word.substr(0,40)));
    }
    Group& group(int i){
        check(i>=0&&i<int(d.groups.size()));
        return d.groups[i];
    }
    void line(int i,Point a,Point b,double width=0){
        check(++d.segments<=500000);
        auto& g=group(i);
        g.box.add(a);g.box.add(b);
        g.lines.push_back({a,b,d.layers[i].rgb,width});
    }
    void ring(int i,Point p,double r){
        check(r>0);
        Point last=p+Point{r,0};
        for(int j=1;j<=48;++j){
            auto q=p+rot({r,0},j*pi/24);
            line(i,last,q);last=q;
        }
        group(i).snaps.push_back(p);
    }
    void rect(int i,Point p,Point half,double a){
        Point last=p+rot(half,a);
        for(int j=0;j<4;j++){
            if(j%2)half.y=-half.y;else half.x=-half.x;
            Point q=p+rot(half,a);
            line(i,last,q);last=q;
            group(i).snaps.push_back(q);
        }
    }
    void pad(const Node& n,const Node& origin){
        S type=n.arg(1),shape=n.arg(2);
        if((type!="smd"&&type!="thru_hole")||(shape!="circle"&&shape!="rect")||
            n.find("padstack")||n.find("remove_unused_layers"))return skip(n);
        auto& at=n.get("at");
        Point p=origin.xy()+rot(at.xy(),origin.angle());
        Point size=n.get("size").xy();size.y=-size.y;
        check(size.x>0&&size.y>0&&(shape!="circle"||size.x==size.y));
        double hole=0;
        if(type=="thru_hole"){
            auto& drill=n.get("drill");
            if(drill.children.size()!=1)return skip(n);
            hole=drill.num(0);check(hole>0&&hole<=std::min(size.x,size.y));
        }else if(n.find("drill"))return skip(n);
        auto& ls=n.get("layers");check(ls.children.size()<=32);
        std::vector<bool> draw(d.layers.size());
        for(auto& l:ls.children){
            if(l.word=="*.Cu")std::fill(draw.begin()+1,draw.end(),true);
            else if(int i=layer(l.word);i>0)draw[i]=true;
            else if(l.word.size()>=3&&l.word.substr(l.word.size()-3)==".Cu")return skip(n);
        }
        if(std::find(draw.begin(),draw.end(),true)==draw.end())return skip(n);
        for(int i=1;i<int(draw.size());++i)if(draw[i]){
            group(i).snaps.push_back(p);
            if(shape=="rect")rect(i,p,size*.5,at.angle());
            else ring(i,p,size.x*.5);
            if(hole)ring(i,p,hole*.5);
        }
    }
    void item(const Node& n){
        auto t=n.word;
        if(t=="footprint"){
            const auto& origin=n.get("at");
            for(auto& f:n.children)if(f.list){
                if(f.word=="pad")pad(f,origin);
                else if(f.word.substr(0,3)=="fp_"||f.word=="zone")skip(f);
            }
        }else if(t=="via"){
            auto& ls=n.get("layers");
            if(!n.children.front().list||ls.children.size()!=2||ls.arg(0)!="F.Cu"||ls.arg(1)!="B.Cu"||
               n.find("padstack")||n.find("remove_unused_layers"))return skip(n);
            Point p=n.get("at").xy();
            double size=n.get("size").num(0),hole=n.get("drill").num(0);
            check(size>hole&&hole>0);
            for(int i=1;i<int(d.layers.size());++i){ring(i,p,size/2);ring(i,p,hole/2);}
        }else if(t=="segment"||t=="gr_line"||t=="gr_rect"||t=="gr_circle"){
            int i=layer(n.get("layer").arg(0));
            if(t=="segment"?i<=0:i!=0)return skip(n);
            auto b=n.get("end").xy();
            if(t=="gr_circle"){
                auto p=n.get("center").xy();ring(i,p,distance(p,b));return;
            }
            auto a=n.get("start").xy();
            if(t=="gr_rect"){rect(i,(a+b)*.5,(a-b)*.5,0);return;}
            double w=t=="segment"?n.get("width").num(0):0;
            check(t!="segment"||(w>0&&w<1000));
            line(i,a,b,w);
            group(i).snaps.push_back(a);group(i).snaps.push_back(b);
        }else if(t!="version"&&t!="generator"&&t!="generator_version"&&t!="general"&&t!="paper"&&
                 t!="layers"&&t!="setup"&&t!="net"&&t!="title_block"&&t!="embedded_fonts")skip(n);
    }
    Drawing build(const Node& root){
        check(root.list&&root.word=="kicad_pcb");
        double version=root.get("version").num(0,99999999);
        check(version>=20211014&&version<=20241229);
        d.units=4;
        d.layers.push_back({"Edge.Cuts",0xffda70});
        for(auto& n:root.get("layers").children){
            S name=n.arg(0);
            if(name.size()<4||name.substr(name.size()-3)!=".Cu")continue;
            check(name.size()<=16&&d.layers.size()<=32&&layer(name)<0);
            d.layers.push_back({std::string(name),name=="F.Cu"?0xff685c:name=="B.Cu"?0x599fff:0x64db98});
        }
        check(layer("F.Cu")>0&&layer("B.Cu")>0);
        for(int i=0;i<int(d.layers.size());++i){d.groups.emplace_back();d.groups.back().layers={i};}
        for(auto& n:root.children){check(n.list);item(n);}
        check(d.segments>0);
        return std::move(d);
    }
};
}
dxf::Drawing parse(std::istream& in){
    std::string data;char buf[8192];
    while(in.read(buf,sizeof buf)||in.gcount()){
        check(data.size()+in.gcount()<=16u*1024*1024);data.append(buf,in.gcount());
    }
    check(in.eof()&&!in.bad()&&data.find('\0')==std::string::npos);
    Lexer lex{data};lex.ws();auto root=lex.read(0);lex.ws();check(lex.s.empty());
    return Board{}.build(root);
}
}
