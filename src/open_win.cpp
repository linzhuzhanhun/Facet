// Keep Win32 headers out of the raylib translation unit.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <imm.h>
#include <filesystem>
#include <vector>
#include <stdexcept>
namespace picker {
std::string native(void* owner,const std::string& patterns,const std::filesystem::path& folder){
    std::wstring filter=L"Facet · 支持的文件";
    filter.push_back(0);
    filter.append(patterns.begin(),patterns.end());
    filter.push_back(0); // c_str supplies the second terminator
    std::vector<wchar_t> name(32768);
    OPENFILENAMEW dialog{};
    dialog.lStructSize=sizeof dialog;
    dialog.hwndOwner=static_cast<HWND>(owner);
    dialog.lpstrFilter=filter.c_str();
    dialog.nFilterIndex=1;
    dialog.lpstrInitialDir=folder.c_str();
    dialog.lpstrTitle=L"Facet · 打开文件";
    dialog.lpstrFile=name.data();
    dialog.nMaxFile=static_cast<DWORD>(name.size());
    dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|
                 OFN_DONTADDTORECENT|OFN_HIDEREADONLY|OFN_NODEREFERENCELINKS;
    if(GetOpenFileNameW(&dialog))return std::filesystem::path(name.data()).u8string();
    if(CommDlgExtendedError())throw std::runtime_error("OpenFileName");
    return {};
}
}

// Only the GLFW canvas owns shortcut input. Native file dialogs and their
// edit controls keep their own associations. Never change IME open status.
void* associateViewportIme(void* window,void* context){
    return ImmAssociateContext(static_cast<HWND>(window),static_cast<HIMC>(context));
}

// Only start the optional sibling from the trusted, unpacked distribution.
// No shell association, PATH search, arguments or inherited handles.
void launchThumbnailSettings(void* owner){
    auto launch=[](){
        std::wstring module(32768,L'\0');
        DWORD n=GetModuleFileNameW(nullptr,module.data(),DWORD(module.size()));
        if(!n||n>=module.size())return false;
        module.resize(n);
        auto dir=std::filesystem::path(module).parent_path()/L"shell";
        if(GetDriveTypeW(dir.root_path().c_str())!=DRIVE_FIXED)return false;
        auto exe=dir/L"FacetThumbSettings.exe";
        for(auto p=exe;p!=p.root_path();p=p.parent_path()){
            DWORD a=GetFileAttributesW(p.c_str());
            if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT)||
               bool(a&FILE_ATTRIBUTE_DIRECTORY)!=(p!=exe))return false;
        }
        STARTUPINFOW start{};
        start.cb=sizeof start;
        PROCESS_INFORMATION child{};
        if(!CreateProcessW(exe.c_str(),nullptr,nullptr,nullptr,FALSE,0,nullptr,dir.c_str(),&start,&child))return false;
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        return true;
    };
    try{if(launch())return;}catch(const std::exception&){}
    MessageBoxW(static_cast<HWND>(owner),
        L"无法打开可选组件 shell\\FacetThumbSettings.exe。请检查完整组件是否位于本地固定磁盘的可信目录，且路径不含链接。未更改文件关联。",
        L"Facet · 资源管理器缩略图设置",MB_OK|MB_ICONINFORMATION);
}
