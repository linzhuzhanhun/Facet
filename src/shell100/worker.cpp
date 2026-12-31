#include "win.h"
#include <cwchar>
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR arg,int){
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
    if(!arg||!*arg)return 1;
    wchar_t* end=nullptr;
    auto value=std::wcstoull(arg,&end,10);
    if(!value||*end)return 1;
    preview::Handle section(reinterpret_cast<HANDLE>(value));
    preview::Mapping data(section.h);
    if(!data.ptr)return 2;
    auto req=data.read();
    if(!preview::render(req,data.body()))return 3;
    req.ready=1;
    data.write(req);
    return 0;
}
