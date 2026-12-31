#include "win.h"
#include "read_budget.h"
#include <atomic>
#include <string>
#include <vector>
#include <new>

namespace {
using namespace preview;
HMODULE module;
std::atomic<long> live{0};
std::atomic_flag busy=ATOMIC_FLAG_INIT;
constexpr HRESULT timeout=HRESULT_FROM_WIN32(ERROR_TIMEOUT);
struct Attributes {
    LPPROC_THREAD_ATTRIBUTE_LIST list=nullptr;
    ~Attributes(){if(list)DeleteProcThreadAttributeList(list);}
};

// Explicit executable, no command interpreter. Only the anonymous mapping
// handle is passed, and the job takes ownership at process creation.
HRESULT execute(HANDLE original,ULONGLONG start){
    wchar_t path[32768];
    DWORD len=GetModuleFileNameW(module,path,32768);
    if(len<4||len>=32768||path[1]!=L':'||path[2]!=L'\\')return E_FAIL;
    wchar_t root[]={path[0],L':',L'\\',0};
    if(GetDriveTypeW(root)!=DRIVE_FIXED)return E_ACCESSDENIED;
    std::wstring dir(path,len);
    dir.resize(dir.find_last_of(L'\\')+1);
    auto exe=dir+L"FacetThumbWorker.exe";
    auto flags=GetFileAttributesW(exe.c_str());
    if(flags==INVALID_FILE_ATTRIBUTES || (flags&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))
        return E_ACCESSDENIED;
    Handle job(CreateJobObjectW(nullptr,nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION bounds{};
    bounds.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE|
        JOB_OBJECT_LIMIT_ACTIVE_PROCESS|JOB_OBJECT_LIMIT_PROCESS_MEMORY;
    bounds.BasicLimitInformation.ActiveProcessLimit=1;
    bounds.ProcessMemoryLimit=512u<<20;
    if(!job.h||!SetInformationJobObject(job.h,JobObjectExtendedLimitInformation,&bounds,sizeof bounds))return E_FAIL;

    SIZE_T size=0;
    InitializeProcThreadAttributeList(nullptr,2,0,&size);
    if(!size||size>65536)return E_FAIL;
    std::vector<BYTE> storage(size);
    Attributes attrs;
    auto list=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if(!InitializeProcThreadAttributeList(list,2,0,&size))return E_FAIL;
    attrs.list=list;
    Handle section(nullptr);
    if(!DuplicateHandle(GetCurrentProcess(),original,GetCurrentProcess(),&section.h,
                        0,TRUE,DUPLICATE_SAME_ACCESS))return E_FAIL;
    if(!UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,&section.h,sizeof section.h,nullptr,nullptr)||
       !UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_JOB_LIST,&job.h,sizeof job.h,nullptr,nullptr))
        return E_FAIL;
    STARTUPINFOEXW si{};
    si.StartupInfo.cb=sizeof si;
    si.StartupInfo.dwFlags=STARTF_USESHOWWINDOW;
    si.StartupInfo.wShowWindow=SW_HIDE;
    si.lpAttributeList=list;
    PROCESS_INFORMATION pi{};
    auto args=L"\""+exe+L"\" "+std::to_wstring(reinterpret_cast<uintptr_t>(section.h));
    if(GetTickCount64()-start>=deadlineMs)return timeout;
    if(!CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,TRUE,
        CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,nullptr,dir.c_str(),&si.StartupInfo,&pi))
        return HRESULT_FROM_WIN32(GetLastError());
    Handle process(pi.hProcess),thread(pi.hThread);
    CloseHandle(section.h);
    section.h=nullptr;
    auto elapsed=GetTickCount64()-start;
    if(elapsed>=deadlineMs||WaitForSingleObject(process.h,deadlineMs-DWORD(elapsed))!=WAIT_OBJECT_0){
        TerminateJobObject(job.h,ERROR_TIMEOUT);
        return timeout;
    }
    DWORD exitCode;
    return GetExitCodeProcess(process.h,&exitCode)&&!exitCode?S_OK:E_FAIL;
}

struct Provider final : IThumbnailProvider,IInitializeWithStream {
    std::atomic<ULONG> refs{1};
    const unsigned kind;
    IStream* stream=nullptr;
    bool used=false;
    explicit Provider(unsigned k):kind(k){++live;}
    ~Provider(){if(stream)stream->Release();--live;}
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{ULONG n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override{
        if(!out)return E_POINTER;
        *out=nullptr;
        if(id==IID_IUnknown||id==__uuidof(IThumbnailProvider))*out=static_cast<IThumbnailProvider*>(this);
        else if(id==__uuidof(IInitializeWithStream))*out=static_cast<IInitializeWithStream*>(this);
        else return E_NOINTERFACE;
        AddRef();return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Initialize(IStream* in,DWORD) override{
        if(!in)return E_INVALIDARG;
        if(stream)return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
        in->AddRef();stream=in;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetThumbnail(UINT cx,HBITMAP* result,WTS_ALPHATYPE* alpha) override try{
        if(!result||!alpha)return E_POINTER;
        *result=nullptr;*alpha=WTSAT_UNKNOWN;
        if(!cx)return E_INVALIDARG;
        if(!stream||used)return E_UNEXPECTED;
        if(busy.test_and_set())return HRESULT_FROM_WIN32(ERROR_BUSY);
        struct Clear{~Clear(){busy.clear();}} clear;
        used=true;
        auto start=GetTickCount64();
        Handle section(CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,capacity,nullptr));
        if(!section.h)return E_OUTOFMEMORY;
        Mapping data(section.h);
        if(!data.ptr)return E_OUTOFMEMORY;
        Header req{magic,kind,std::min(cx,side),0,0};
        HRESULT last=S_OK;
        auto state=readBounded(data.body(),req.length,[&]{return GetTickCount64()-start;},
            [&](BYTE* dest,uint32_t count,uint32_t& got,bool& eof){
                ULONG n=0;
                last=stream->Read(dest,count,&n);
                got=n;eof=last==S_FALSE;
                return SUCCEEDED(last);
            });
        switch(state){
        case ReadResult::timeout:return timeout;
        case ReadResult::tooLarge:return HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE);
        case ReadResult::failed:return last;
        case ReadResult::empty:return E_INVALIDARG;
        case ReadResult::ok:break;
        }
        if(!req.valid())return E_INVALIDARG;
        data.write(req);
        HRESULT hr=execute(section.h,start);
        if(FAILED(hr))return hr;
        if(!data.read().matches(req)||!premultiplied(data.body(),req.width))return E_FAIL;
        BITMAPINFO info{};
        auto& h=info.bmiHeader;
        h.biSize=sizeof h;h.biWidth=LONG(req.width);h.biHeight=-LONG(req.width);
        h.biPlanes=1;h.biBitCount=32;h.biCompression=BI_RGB;
        void* bits=nullptr;
        auto bitmap=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!bitmap||!bits){if(bitmap)DeleteObject(bitmap);return E_OUTOFMEMORY;}
        memcpy(bits,data.body(),req.width*req.width*4);
        *result=bitmap;*alpha=WTSAT_ARGB;return S_OK;
    }catch(...){return E_FAIL;}
};

struct Factory final:IClassFactory{
    std::atomic<ULONG> refs{1};
    unsigned kind;
    explicit Factory(unsigned k):kind(k){++live;}
    ~Factory(){--live;}
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{ULONG n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override{
        if(!out)return E_POINTER;
        *out=nullptr;
        if(id!=IID_IUnknown&&id!=IID_IClassFactory)return E_NOINTERFACE;
        *out=static_cast<IClassFactory*>(this);AddRef();return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* parent,REFIID id,void** out) override{
        if(!out)return E_POINTER;
        *out=nullptr;
        if(parent)return CLASS_E_NOAGGREGATION;
        auto p=new(std::nothrow) Provider(kind);
        if(!p)return E_OUTOFMEMORY;
        auto hr=p->QueryInterface(id,out);p->Release();return hr;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL lock) override{live+=lock?1:-1;return S_OK;}
};
}
BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,LPVOID){if(reason==DLL_PROCESS_ATTACH)module=h;return TRUE;}
extern "C" HRESULT WINAPI DllCanUnloadNow(){return live?S_FALSE:S_OK;}
extern "C" HRESULT WINAPI DllGetClassObject(REFCLSID id,REFIID iid,void** out){
    if(!out)return E_POINTER;
    *out=nullptr;
    for(unsigned i=0;i<3;i++)if(id==preview::classes[i]){
        auto f=new(std::nothrow) Factory(i+1);
        if(!f)return E_OUTOFMEMORY;
        auto hr=f->QueryInterface(iid,out);f->Release();return hr;
    }
    return CLASS_E_CLASSNOTAVAILABLE;
}
