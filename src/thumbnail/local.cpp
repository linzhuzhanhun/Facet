// Explicit, trusted working directory only. Never called by the Shell provider.
#include <filesystem>
#include <vector>
#include <algorithm>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__) && __has_include(<linux/openat2.h>)
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <linux/openat2.h>
#if defined(SYS_openat2)
#define FACET_OPENAT2 1
#endif
#endif
namespace thumb {
namespace fs=std::filesystem;
bool leaf(const std::string& name){
    if(name.empty() || name.size()>240 || name.front()=='.' || name.back()==' ' ||
       name.back()=='.' || name.find_first_of("/\\:*?\"<>|")!=name.npos)return false;
    for(unsigned char c:name)if(c<32 || c==127)return false;
    auto stem=name.substr(0,name.find('.'));
    while(!stem.empty() && stem.back()==' ')stem.pop_back();
    for(auto& c:stem)if(c>='a'&&c<='z')c-=32;
    if(stem.rfind("LPT",0)==0 || stem.rfind("COM",0)==0){
        auto n=stem.substr(3);
        if((n.size()==1 && n[0]>='0' && n[0]<='9') || n==u8"¹" || n==u8"²" || n==u8"³")return false;
    }
    return !stem.empty() && stem!="CON" && stem!="PRN" && stem!="AUX" && stem!="NUL"
        && stem!="CONIN$" && stem!="CONOUT$";
}
bool localFolder(){
#ifdef _WIN32
    auto p=fs::current_path();
    auto drive=p.root_name().wstring();
    wchar_t target[1024];
    if(drive.size()!=2 || drive[1]!=L':' || !QueryDosDeviceW(drive.c_str(),target,1024)
       || std::wstring(target).rfind(L"\\Device\\HarddiskVolume",0)!=0
       || GetDriveTypeW(p.root_path().c_str())!=DRIVE_FIXED)return false;
    auto dir=p.root_path();
    for(const auto& part:p.relative_path()){
        dir/=part;
        auto attrs=GetFileAttributesW(dir.c_str());
        if(attrs==INVALID_FILE_ATTRIBUTES || (attrs&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    }
    return true;
#elif defined(FACET_OPENAT2)
    struct statfs st{};
    if(statfs(".",&st))return false;
    switch(static_cast<unsigned>(st.f_type)){
    case 0xef53:case 0x9123683e:case 0x58465342:case 0x794c7630:case 0x01021994:return true;
    default:return false;
    }
#else
    return false;
#endif
}
bool localRead(const std::string& name,size_t limit,std::vector<unsigned char>& data){
    if(!leaf(name))return false;
#ifdef _WIN32
    auto path=fs::u8path(name);
    HANDLE h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                         FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;
    struct Guard{HANDLE h;~Guard(){CloseHandle(h);}} guard{h};
    BY_HANDLE_FILE_INFORMATION st{};
    if(GetFileType(h)!=FILE_TYPE_DISK || !GetFileInformationByHandle(h,&st) ||
       (st.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_OFFLINE))
       || st.nNumberOfLinks!=1 || st.nFileSizeHigh || !st.nFileSizeLow || st.nFileSizeLow>limit)return false;
    data.resize(st.nFileSizeLow);
    DWORD n=0;
    return ReadFile(h,data.data(),st.nFileSizeLow,&n,nullptr) && n==data.size();
#elif defined(FACET_OPENAT2)
    open_how how{};
    how.flags=O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK|O_NOCTTY;
    how.resolve=RESOLVE_BENEATH|RESOLVE_NO_XDEV|RESOLVE_NO_SYMLINKS;
    int fd=syscall(SYS_openat2,AT_FDCWD,name.c_str(),&how,sizeof how);
    if(fd<0)return false;
    struct Guard{int fd;~Guard(){close(fd);}} guard{fd};
    struct stat st{};
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_nlink!=1||st.st_size<=0||size_t(st.st_size)>limit)return false;
    data.resize(st.st_size);
    return read(fd,data.data(),data.size())==ssize_t(data.size());
#else
    return false;
#endif
}
}
