#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace manage {
using Str=std::wstring;
using Bytes=std::vector<uint8_t>;
struct Value {
    uint32_t type;
    Bytes data;
    bool operator==(const Value& b)const{return type==b.type&&data==b.data;}
};
using Maybe=std::optional<Value>;
inline void require(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
inline Value stringValue(Str s){
    Bytes data;
    s.push_back(0);
    for(auto c:s){
        require(uint32_t(c)<=65535,"UTF-16");
        data.push_back(uint8_t(c));data.push_back(uint8_t(c>>8));
    }
    return {1,data};
}
inline Str decode(const Value& v){
    require(v.type==1&&v.data.size()>=2&&v.data.size()%2==0,"not REG_SZ");
    Str s;
    for(size_t i=0;i<v.data.size();i+=2)s+=wchar_t(v.data[i]+256*v.data[i+1]);
    require(s.find(L'\0')==s.size()-1,"invalid REG_SZ");
    s.pop_back();return s;
}
inline const Str classes=L"Software\\Classes\\", state=L"Software\\Facet\\Shell101";
inline const Str iid=L"{E357FCCD-A995-4576-B01F-234630154E96}";
inline Str cls(unsigned mode){
    require(mode>=1&&mode<=3,"invalid mode");
    return L"{09187abc-76df-45e2-9468-6384a684b80"+std::to_wstring(mode)+L"}";
}
inline bool ours(const Maybe& v){
    if(!v||v->type!=1||v->data.size()<76)return false;
    // Also recognize noncanonical case and missing trailing NUL.
    for(unsigned i=1;i<=3;i++){
        auto x=stringValue(cls(i));
        for(size_t k=0;k<76;k++){
            auto c=v->data[k];
            if(c>='A'&&c<='F')c+='a'-'A';
            if(c!=x.data[k])break;
            if(k==75)return true;
        }
    }
    return false;
}
struct Paths {
    Str name,ext,shell,slot;
    explicit Paths(Str n):name(n),ext(classes+L"."+n),shell(ext+L"\\ShellEx"),slot(shell+L"\\"+iid){
        require(n==L"fbx"||n==L"stl","expected fbx or stl");
    }
    bool valid(unsigned m)const{return name==L"fbx"?(m==1||m==2):m==3;}
};
struct Command {Paths p;unsigned mode;bool apply,status;};
inline Command parse(std::vector<Str> args){
    require(!args.empty()&&args.size()<=3,"usage");
    Paths p(args[0]);
    Str op=args.size()<2?L"status":args[1];
    bool status=op==L"status",apply=args.size()==3&&args[2]==L"--apply";
    require(args.size()!=3||(!status&&(apply||args[2]==L"--dry-run")),"usage");
    unsigned mode=op==L"auto"?1:op==L"white"?(p.name==L"fbx"?2:3):0;
    require(mode?p.valid(mode):status||op==L"disable","unsupported action");
    return {p,mode,apply,status};
}

// HKCU only. Production mutation methods require one live KTM transaction.
struct Registry {
    virtual bool exists(const Str& key)=0;
    virtual Maybe get(const Str& key,const Str& name=L"")=0;
    virtual bool shape(const Str& key,unsigned children,unsigned values)=0;
    virtual void put(const Str& key,const Str& name,const Maybe& value)=0;
    virtual void eraseEmpty(const Str& key)=0;
    virtual ~Registry()=default;
};
struct Record {
    unsigned mode=0,created=0;
    bool createdState=false;
    Maybe previous;
    Str dll,priorShell;
};
inline uint32_t checksum(const Bytes& data,size_t end){
    uint32_t v=2166136261u;
    for(size_t i=0;i<end;i++)v=(v^data[i])*16777619u;
    return v;
}
inline Value encode(const Record& r){
    Bytes b;
    auto add=[&](uint32_t n){for(int i=0;i<4;i++,n>>=8)b.push_back(uint8_t(n));};
    auto field=[&](const Bytes& d){
        require(d.size()<=8192,"value too large");
        add(uint32_t(d.size()));b.insert(b.end(),d.begin(),d.end());
    };
    add(0x01343646);add(r.mode);add(r.created|(r.createdState?8u:0u));
    add(r.previous?1:0);
    if(r.previous){add(r.previous->type);field(r.previous->data);}
    field(stringValue(r.dll).data);field(stringValue(r.priorShell).data);
    add(checksum(b,b.size()));return {3,b};
}
inline Record unpack(const Value& value,const Paths& p){
    auto& b=value.data;
    require(value.type==3&&b.size()<=25000,"bad receipt type/size");
    size_t at=0;
    auto read=[&](){
        require(b.size()-at>=4,"short receipt");uint32_t x=0;
        for(int i=0;i<4;i++)x|=uint32_t(b[at++])<<(8*i);
        return x;
    };
    auto field=[&](){
        size_t n=read();require(n<=8192&&n<=b.size()-at,"bad length");
        at+=n;return Bytes(b.begin()+at-n,b.begin()+at);
    };
    require(read()==0x01343646,"receipt version/view");
    Record r;r.mode=read();r.created=read();
    r.createdState=(r.created&8)!=0; r.created&=~8u; // Old receipts never claim ownership.
    require(p.valid(r.mode)&&(r.created==0||r.created==4||r.created==6||r.created==7),"receipt flags");
    auto present=read();require(present<=1&&(!present||!r.created),"receipt state");
    if(present)r.previous=Value{read(),field()};
    r.dll=decode({1,field()});r.priorShell=decode({1,field()});
    require(at+4==b.size()&&checksum(b,b.size()-4)==read()&&!ours(r.previous)&&!r.dll.empty(),"corrupt receipt");
    return r;
}

inline Str classKey(unsigned mode){return classes+L"CLSID\\"+cls(mode);}
inline Str server(unsigned m){return classKey(m)+L"\\InprocServer32";}
inline void verify(Registry& db,const Paths& p,const Record& r){
    auto key=classKey(r.mode),sub=server(r.mode);
    require(db.get(p.slot)==stringValue(cls(r.mode)),"provider changed externally");
    require(db.shape(key,1,0)&&db.shape(sub,0,2)&&db.get(sub)==stringValue(r.dll)&&
            db.get(sub,L"ThreadingModel")==stringValue(L"Apartment"),"COM class changed externally");
}
inline void removeClass(Registry& db,unsigned m){
    db.put(server(m),L"",{});db.put(server(m),L"ThreadingModel",{});
    db.eraseEmpty(server(m));db.eraseEmpty(classKey(m));
}
inline bool change(Registry& db,const Command& c,const Str& dll,const Str& resolved){
    auto& p=c.p;
    auto stored=db.get(state,p.name),current=db.get(p.slot);
    Record r;
    if(stored){
        r=unpack(*stored,p);verify(db,p,r);
        if(c.status)return false;
        if(c.mode)require(r.dll==dll,"different installation; disable first");
        if(c.mode==r.mode)return false;
    }else{
        require(!ours(current),"missing receipt; refuse takeover");
        if(!c.mode)return false;
        // Propagate ownership through overlapping FBX/STL sessions. Never
        // infer ownership merely from an empty pre-existing management key.
        r.createdState=!db.exists(state);
        Paths other(p.name==L"fbx"?L"stl":L"fbx");
        if(auto sibling=db.get(state,other.name)){
            auto prior=unpack(*sibling,other);
            if(prior.createdState){verify(db,other,prior);r.createdState=true;}
        }
        r.previous=current;r.priorShell=resolved;r.dll=dll;
        r.created=(!db.exists(p.ext)?1:0)|(!db.exists(p.shell)?2:0)|(!db.exists(p.slot)?4:0);
    }
    unsigned old=r.mode;
    if(c.mode){
        require(!dll.empty()&&!db.exists(classKey(c.mode)),"COM name collision");
        r.mode=c.mode;
        auto record=encode(r);
        unpack(record,p);
        if(c.apply){
            db.put(server(c.mode),L"",stringValue(dll));
            db.put(server(c.mode),L"ThreadingModel",stringValue(L"Apartment"));
            db.put(state,p.name,record);
            db.put(p.slot,L"",stringValue(cls(c.mode)));
            verify(db,p,r);
            require(db.get(state,p.name)==record,"receipt readback");
        }
    }else if(c.apply){
        db.put(p.slot,L"",r.previous);
        require(db.get(p.slot)==r.previous,"restore readback");
        for(auto& pair:std::array<std::pair<unsigned,Str>,3>{{{4,p.slot},{2,p.shell},{1,p.ext}}})
            if((r.created&pair.first)&&db.shape(pair.second,0,0))db.eraseEmpty(pair.second);
        db.put(state,p.name,{});
        if(r.createdState&&db.shape(state,0,0))db.eraseEmpty(state);
    }
    if(c.apply&&old)removeClass(db,old);
    return true;
}
}
