#pragma once
#include "manage.h"
#include "win.h"
#include <ktmw32.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <cstdio>
#include <fcntl.h>
#include <io.h>

namespace {
using namespace manage;
static_assert(sizeof(void*)==8,"x64 Shell only");
constexpr DWORD view=KEY_WOW64_64KEY;
void checked(LONG rc){
    if(rc!=ERROR_SUCCESS)throw std::runtime_error("Win32 "+std::to_string(rc));
}
struct Key {
    HKEY h=nullptr;
    Key()=default;
    Key(const Key&)=delete;
    ~Key(){if(h)RegCloseKey(h);}
};
struct Store:Registry {
    HKEY root;
    HANDLE tx=nullptr;
    explicit Store(HKEY hive):root(hive){}
    Store(const Store&)=delete;
    ~Store(){
        if(tx){RollbackTransaction(tx);CloseHandle(tx);}
    }
    void begin(){
        require(root==HKEY_CURRENT_USER&&!tx,"HKCU only");
        HANDLE t=CreateTransaction(nullptr,nullptr,0,0,0,15000,nullptr);
        if(t==INVALID_HANDLE_VALUE)checked(GetLastError());
        tx=t;
    }
    void commit(){
        require(tx!=nullptr,"no transaction");
        if(!CommitTransaction(tx))checked(GetLastError());
        CloseHandle(tx);tx=nullptr;
    }
    bool open(Key& key,const Str& path,REGSAM access=KEY_READ){
        auto rc=tx?RegOpenKeyTransactedW(root,path.c_str(),0,access|view,&key.h,tx,nullptr):
                   RegOpenKeyExW(root,path.c_str(),0,access|view,&key.h);
        if(rc==ERROR_FILE_NOT_FOUND||rc==ERROR_PATH_NOT_FOUND)return false;
        checked(rc);return true;
    }
    bool exists(const Str& path) override{Key k;return open(k,path);}
    Maybe get(const Str& path,const Str& name=L"") override{
        Key key;
        if(!open(key,path))return {};
        DWORD type=0,n=25000;
        Bytes data(n);
        auto rc=RegQueryValueExW(key.h,name.c_str(),nullptr,&type,data.data(),&n);
        if(rc==ERROR_FILE_NOT_FOUND)return {};
        checked(rc);data.resize(n);return Value{type,std::move(data)};
    }
    bool shape(const Str& path,unsigned kids,unsigned values) override{
        Key key;
        if(!open(key,path))return false;
        DWORD nk=0,nv=0;
        checked(RegQueryInfoKeyW(key.h,nullptr,nullptr,nullptr,&nk,nullptr,nullptr,&nv,
                                 nullptr,nullptr,nullptr,nullptr));
        return nk==kids&&nv==values;
    }
    void put(const Str& path,const Str& name,const Maybe& v) override{
        require(tx!=nullptr,"read only");
        Key k;
        if(v){
            checked(RegCreateKeyTransactedW(root,path.c_str(),0,nullptr,REG_OPTION_NON_VOLATILE,
                KEY_SET_VALUE|view,nullptr,&k.h,nullptr,tx,nullptr));
            checked(RegSetValueExW(k.h,name.c_str(),0,v->type,v->data.data(),DWORD(v->data.size())));
        }else{
            require(open(k,path,KEY_SET_VALUE),"missing target");
            checked(RegDeleteValueW(k.h,name.c_str()));
        }
    }
    void eraseEmpty(const Str& path) override{
        require(tx&&shape(path,0,0),"nonempty key");
        checked(RegDeleteKeyTransactedW(root,path.c_str(),view,0,tx,nullptr));
    }
};

Str location(){
    wchar_t p[4096];
    auto n=GetModuleFileNameW(nullptr,p,4096);
    require(n>3&&n<4000&&p[1]==L':'&&p[2]==L'\\',"local directory required");
    Str path(p,n);
    require(GetDriveTypeW(path.substr(0,3).c_str())==DRIVE_FIXED,"fixed drive required");
    path.resize(path.rfind(L'\\')+1);
    auto check=[](const Str& file,bool dir){
        auto attr=GetFileAttributesW(file.c_str());
        require(attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_REPARSE_POINT)&&
                bool(attr&FILE_ATTRIBUTE_DIRECTORY)==dir,"missing or redirected components");
    };
    for(auto i=path.find(L'\\',3);i!=Str::npos;i=path.find(L'\\',i+1))check(path.substr(0,i),true);
    check(path+L"FacetThumb.dll",false);check(path+L"FacetThumbWorker.exe",false);
    return path+L"FacetThumb.dll";
}
Str association(const Str& ext,ASSOCSTR what){
    wchar_t value[512]={};DWORD n=512;
    auto rc=AssocQueryStringW(ASSOCF_NONE,what,ext.c_str(),
        what==ASSOCSTR_SHELLEXTENSION?iid.c_str():nullptr,value,&n);
    return rc==S_OK?Str(value):Str();
}
Str safe(Str v){
    if(v.empty())return L"(未知或空)";
    if(v.size()>128)return L"(长值)";
    for(auto& ch:v)if(!(ch>=32&&ch<=126))ch=L'?';
    return v;
}
Str show(const Maybe& v){
    if(!v)return L"(未设置)";
    try{return safe(decode(*v));}
    catch(...){return L"(原始类型 "+std::to_wstring(v->type)+L", 字节 "+std::to_wstring(v->data.size())+L")";}
}
void ordinaryUser(){
        preview::Handle token(nullptr);
        if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token.h))checked(GetLastError());
        TOKEN_ELEVATION e{};DWORD n;
        if(!GetTokenInformation(token.h,TokenElevation,&e,sizeof e,&n))checked(GetLastError());
        require(!e.TokenIsElevated,"run as ordinary user");
 }
void checkClass(unsigned mode){
    Store machine(HKEY_LOCAL_MACHINE);
    require(!machine.exists(classKey(mode)),"machine CLSID collision");
}
}
