// Registration-free, direct DLL/COM integration check. No association changes.
#include "win.h"
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <stdexcept>
static void check(bool value){if(!value)throw std::runtime_error("test");}
int wmain(int argc,wchar_t** argv)try{
    if(argc!=4)return 2; // mode (1/2/3), input, expected success (1/0)
    int kind=_wtoi(argv[1]);check(kind>=1&&kind<=3);
    auto path=std::filesystem::path(argv[2]);
    auto n=std::filesystem::file_size(path);check(n<=preview::limit+1);
    std::string buf(size_t(n),' ');
    check(bool(std::ifstream(path,std::ios::binary).read(buf.data(),n)));
    check(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
    wchar_t app[32768];auto len=GetModuleFileNameW(nullptr,app,32768);check(len&&len<32768);
    auto dll=std::filesystem::path(app).parent_path()/L"FacetThumb.dll";
    auto h=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    check(h!=nullptr);
    auto factory=reinterpret_cast<decltype(&DllGetClassObject)>(GetProcAddress(h,"DllGetClassObject"));
    auto unload=reinterpret_cast<decltype(&DllCanUnloadNow)>(GetProcAddress(h,"DllCanUnloadNow"));
    check(factory&&unload&&unload()==S_OK);
    IClassFactory* f=nullptr;
    check(SUCCEEDED(factory(preview::classes[kind-1],IID_PPV_ARGS(&f))));
    IInitializeWithStream* init=nullptr;
    check(SUCCEEDED(f->CreateInstance(nullptr,IID_PPV_ARGS(&init))));
    f->Release();
    IStream* stream=nullptr;
    check(SUCCEEDED(CreateStreamOnHGlobal(nullptr,TRUE,&stream)));
    check(SUCCEEDED(stream->Write(buf.data(),ULONG(n),nullptr)));
    check(SUCCEEDED(stream->Seek({},STREAM_SEEK_SET,nullptr)));
    check(init->Initialize(stream,STGM_READ)==S_OK);
    check(FAILED(init->Initialize(stream,STGM_READ)));
    stream->Release();
    IThumbnailProvider* provider=nullptr;
    check(SUCCEEDED(init->QueryInterface(IID_PPV_ARGS(&provider))));
    init->Release();check(unload()==S_FALSE);
    HBITMAP bm=nullptr;WTS_ALPHATYPE alpha=WTSAT_UNKNOWN;
    HRESULT hr=provider->GetThumbnail(192,&bm,&alpha);
    printf("GetThumbnail hr=%08lx\n",static_cast<unsigned long>(hr));
    if(_wtoi(argv[3])){
        DIBSECTION d{};
        check(hr==S_OK&&bm&&alpha==WTSAT_ARGB&&GetObjectW(bm,sizeof d,&d)==sizeof d);
        check(d.dsBm.bmBitsPixel==32&&d.dsBm.bmWidth==192&&d.dsBm.bmHeight==192);
        check(preview::premultiplied(static_cast<BYTE*>(d.dsBm.bmBits),192));
        auto pixel=static_cast<const BYTE*>(d.dsBm.bmBits);
        unsigned hash=2166136261u,red=0;
        for(unsigned i=0;i<192*192*4;i++){
            hash=(hash^pixel[i])*16777619u;
            if(i%4==0&&pixel[i+2]>pixel[i]+50&&pixel[i+2]>pixel[i+1]+50)++red;
        }
        printf("BGRA %08x RED %u\n",hash,red);
        DeleteObject(bm);
    }else check(FAILED(hr)&&!bm&&alpha==WTSAT_UNKNOWN);
    provider->Release();check(unload()==S_OK);
    FreeLibrary(h);CoUninitialize();return 0;
}catch(...){return 1;}
