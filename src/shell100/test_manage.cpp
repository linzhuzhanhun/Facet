#include "settings.h"
#include <map>
#include <iostream>
using namespace manage;
using Tree=std::map<Str,std::map<Str,Value>>;
struct Fake:Registry{
    Tree data;
    int writes=0,fail=0;
    void step(){if(++writes==fail)throw std::runtime_error("interrupted");}
    bool exists(const Str& k)override{return data.count(k);}
    Maybe get(const Str& k,const Str& n=L"")override{
        if(!exists(k)||!data.at(k).count(n))return {};
        return data.at(k).at(n);
    }
    bool shape(const Str& k,unsigned sub,unsigned count)override{
        if(!exists(k)||data.at(k).size()!=count)return false;
        unsigned children=0;
        for(auto& x:data)if(x.first.substr(0,x.first.rfind(L'\\'))==k)++children;
        return children==sub;
    }
    void put(const Str& k,const Str& n,const Maybe& v)override{
        step();
        if(v){
            for(auto i=k.find(L'\\');i!=Str::npos;i=k.find(L'\\',i+1))data.try_emplace(k.substr(0,i));
            data[k][n]=*v;
        }else require(data.at(k).erase(n)==1,"missing value");
    }
    void eraseEmpty(const Str& k)override{
        step();require(shape(k,0,0),"not empty");data.erase(k);
    }
};
static const Str dll=L"C:\\Facet 测试\\FacetThumb.dll";
static Paths p(L"fbx");
static void ok(bool b){require(b,"assertion");}
static int apply(Fake& db,Command cmd,int fail=0,Str file=dll){
    Fake tx=db;tx.writes=0;tx.fail=fail;
    bool changed=change(tx,cmd,file,L"prior via ProgID");
    ok(changed&&cmd.apply?tx.writes>0:tx.writes==0);
    tx.step(); // commit boundary
    if(cmd.apply)db.data=tx.data;
    return tx.writes-1;
}
static unsigned faults;
static void exercise(Fake& db,Command c){
    auto before=db;
    auto steps=apply(db,c);
    ok(steps>0);
    for(int i=1;i<=steps+1;i++){
        Fake broken=before;
        try{apply(broken,c,i);ok(false);}
        catch(const std::runtime_error& e){ok(std::string(e.what())=="interrupted");}
        ok(broken.data==before.data);++faults;
    }
}
static void refuse(Fake db,Command c,Str file=dll){
    auto before=db.data;
    try{apply(db,c,0,file);}catch(const std::runtime_error&){ok(before==db.data);return;}
    ok(false);
}
static void panel(){
    Fake db;
    ok(spaceProvider(spaceId,L"C:\\Space Thumbnails\\space_thumbnails_windows_dll.dll"));
    ok(spaceProvider(L"{bf2644df-ae9c-4524-8bfd-2d531b837e97}",L"SPACE_THUMBNAILS_WINDOWS_DLL.DLL"));
    ok(!spaceProvider(spaceId,L"other_space_thumbnails_windows_dll.dll"));
    ok(!spaceProvider(cls(1),L"space_thumbnails_windows_dll.dll"));
    auto original=stringValue(spaceId);
    db.put(p.slot,L"",original);
    auto snapshot=[&](){return Snapshot{db.get(state,p.name),db.get(p.slot),spaceId,L"prog",dll};};
    Preview plan{parse({L"fbx",L"auto"}),snapshot()};
    auto commit=[&](bool yes,Str shell=spaceId,Str prog=L"prog",Str file=dll){
        return confirmed(db,plan,yes,shell,prog,file);
    };
    auto stale=[&](Str shell=spaceId,Str prog=L"prog",Str file=dll){
        auto before=db.data;
        try{commit(true,shell,prog,file);}catch(const std::runtime_error&){ok(db.data==before);return;}
        ok(false);
    };
    int w=db.writes;
    ok(!commit(false)&&db.writes==w);
    stale(L"new"); stale(spaceId,L"new");stale(spaceId,L"prog",L"copy");
    db.put(p.slot,L"",stringValue(L"{other}"));stale();
    db.put(p.slot,L"",original);
    ok(commit(true)&&db.get(p.slot)==stringValue(cls(1)));
    stale();
    plan={parse({L"fbx",L"white"}),snapshot()};
    ok(commit(true)&&db.get(p.slot)==stringValue(cls(2)));
    plan={parse({L"fbx",L"disable"}),snapshot()};plan.snapshot.dll.clear();
    ok(!commit(false)&&db.get(p.slot)==stringValue(cls(2)));
    ok(commit(true,spaceId,L"prog",L"")&&db.get(p.slot)==original);
    std::cout<<"panel consent, cancellation, stale slot/receipt/ProgID/Shell/path, switch and restore passed\n";
}
int main(){
    panel();
    auto automatic=parse({L"fbx",L"auto",L"--apply"});
    auto white=parse({L"fbx",L"white",L"--apply"});
    auto disable=parse({L"fbx",L"disable",L"--apply"});
    auto stl=parse({L"stl",L"white",L"--apply"});
    auto off=parse({L"stl",L"disable",L"--apply"});
    for(auto original:std::vector<Maybe>{{},Value{1,{}},Value{3,{0,8,255}},stringValue(spaceId)}){
        Fake db;
        db.put(classes+L"Other",L"",stringValue(L"untouched"));
        if(original)db.put(p.slot,L"",original);
        auto before=db.data;
        ok(!apply(db,parse({L"fbx",L"auto"}))&&!apply(db,parse({L"fbx"}))&&db.data==before);
        exercise(db,automatic);
        ok(!apply(db,automatic));
        auto rec=unpack(*db.get(state,p.name),p);
        ok(rec.previous==original&&rec.priorShell==L"prior via ProgID");
        auto altered=db;
        altered.put(p.slot,L"",stringValue(L"later"));
        refuse(altered,disable);refuse(altered,white);
        altered=db;altered.put(server(1),L"extra",stringValue(L"other"));
        refuse(altered,disable);
        altered=db;altered.data[state][p.name].data.back()^=1;
        refuse(altered,disable);
        altered=db;altered.put(state,p.name,{});
        refuse(altered,disable);
        refuse(db,white,L"D:\\copy.dll");
        exercise(db,stl);exercise(db,white);
        ok(db.get(stl.p.slot)==stringValue(cls(3)));
        exercise(db,disable);
        ok(db.get(p.slot)==original&&db.exists(p.ext)==bool(original)&&!apply(db,disable));
        exercise(db,off);
        ok(!db.exists(state));
        ok(!db.exists(stl.p.ext)&&!db.exists(classKey(1))&&!db.exists(classKey(2))&&!db.exists(classKey(3)));
    }
    Fake both;
    exercise(both,stl);exercise(both,automatic);exercise(both,off);
    ok(both.exists(state));exercise(both,disable);ok(!both.exists(state));
    Fake existing;existing.data[state]={};
    apply(existing,white);apply(existing,stl);apply(existing,disable);apply(existing,off);
    ok(existing.shape(state,0,0));
    Fake added;apply(added,automatic);
    added.put(state,L"user",stringValue(L"keep"));
    added.put(state+L"\\child",L"",stringValue(L"keep"));
    exercise(added,disable);ok(added.shape(state,1,1));
    Fake legacy;apply(legacy,automatic);
    auto record=unpack(*legacy.get(state,p.name),p);
    record.createdState=false;legacy.put(state,p.name,encode(record));
    apply(legacy,disable);ok(legacy.shape(state,0,0));
    Fake x;x.data[classKey(1)]={};refuse(x,automatic);
    Fake y;y.put(p.slot,L"other",stringValue(L"keep"));
    y.put(p.ext,L"",stringValue(L"default.open"));
    auto initial=y.data;apply(y,white);apply(y,disable);
    for(auto& item:initial)ok(y.data.at(item.first)==item.second);
    for(auto bad:std::vector<std::vector<Str>>{{L"exe"},{L"fbx",L"status",L"--apply"},
            {L"stl",L"auto"},{L"fbx",L"auto",L"yes"}}){
        try{parse(bad);}catch(const std::runtime_error&){continue;}ok(false);
    }
    std::cout<<"mock HKCU: exact restore, conflicts, malformed receipt, independent formats, "<<faults<<" interrupted writes/commits passed\n";
}
