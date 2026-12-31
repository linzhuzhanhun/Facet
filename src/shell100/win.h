#pragma once
#include "wire.h"
#include <windows.h>
#include <propsys.h>
#include <thumbcache.h>
namespace preview {
// Separate class IDs let a later opt-in association select format and policy
// without obtaining the original name or changing the default open application.
constexpr CLSID classes[]={
 {0x09187abc,0x76df,0x45e2,{0x94,0x68,0x63,0x84,0xa6,0x84,0xb8,0x01}},
 {0x09187abc,0x76df,0x45e2,{0x94,0x68,0x63,0x84,0xa6,0x84,0xb8,0x02}},
 {0x09187abc,0x76df,0x45e2,{0x94,0x68,0x63,0x84,0xa6,0x84,0xb8,0x03}}
};
struct Handle {
    HANDLE h;
    explicit Handle(HANDLE v):h(v){}
    Handle(const Handle&)=delete;
    ~Handle(){if(h)CloseHandle(h);}
};
struct Mapping {
    uint8_t* ptr;
    explicit Mapping(HANDLE h):ptr(static_cast<uint8_t*>(MapViewOfFile(h,FILE_MAP_WRITE,0,0,capacity))){}
    Mapping(const Mapping&)=delete;
    ~Mapping(){if(ptr)UnmapViewOfFile(ptr);}
    Header read()const{Header h;memcpy(&h,ptr,sizeof h);return h;}
    void write(Header h){memcpy(ptr,&h,sizeof h);}
    uint8_t* body()const{return ptr+sizeof(Header);}
};
}
