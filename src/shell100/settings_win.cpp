#include "store_win.h"
#include "settings.h"
namespace {
using namespace manage;
constexpr int formatBox=201,actionBox=202,details=203,refresh=204,applyButton=205;
std::optional<Preview> pending;
Str extension(HWND w){
    return SendDlgItemMessageW(w,formatBox,CB_GETCURSEL,0,0)==1?L"stl":L"fbx";
}
void item(HWND w,int box,const Str& text){
    require(SendDlgItemMessageW(w,box,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()))>=0,"control");
}
void actions(HWND w){
    SendDlgItemMessageW(w,actionBox,CB_RESETCONTENT,0,0);
    item(w,actionBox,L"仅查询状态");
    item(w,actionBox,modeText(0));
    item(w,actionBox,modeText(2));
    if(extension(w)==L"fbx")item(w,actionBox,modeText(1));
    SendDlgItemMessageW(w,actionBox,CB_SETCURSEL,0,0);
}
Str shell(const Paths& p){return association(L"."+p.name,ASSOCSTR_SHELLEXTENSION);}
Str progId(const Paths& p){return association(L"."+p.name,ASSOCSTR_PROGID);}
Str label(const Str& id){
    for(unsigned m=1;m<=3;++m)if(!_wcsicmp(id.c_str(),cls(m).c_str()))
        return m==1?L"Facet · 内嵌材质":L"Facet · 白模";
    if(id.size()==38&&id.front()==L'{'&&id.back()==L'}'&&
       id.find_first_not_of(L"{}0123456789abcdefABCDEF-")==Str::npos){
        try{
            Store merged(HKEY_CLASSES_ROOT);
            if(sameAscii(id,spaceId)){
                auto serverValue=merged.get(L"CLSID\\"+id+L"\\InprocServer32");
                if(serverValue&&spaceProvider(id,decode(*serverValue)))
                    return L"Space Thumbnails  "+id;
                return L"Space Thumbnails 标识（组件未确认）  "+id;
            }
            if(auto value=merged.get(L"CLSID\\"+id)){
                auto name=decode(*value);
                if(!name.empty()&&name.size()<=80&&name.find_first_of(L"\r\n\t")==Str::npos)
                    return name+L"  "+id;
            }
        }catch(const std::exception&){ /* The class description is optional. */ }
    }
    return id.empty()?L"未查到有效提供器":L"其他提供器  "+safe(id);
}
void previewChange(HWND w){
    pending.reset();
    EnableWindow(GetDlgItem(w,applyButton),FALSE);
    Paths p(extension(w));
    auto action=SendDlgItemMessageW(w,actionBox,CB_GETCURSEL,0,0);
    require(action>=0&&action<=3,"selection");
    auto cmd=parse({p.name,action==0?L"status":action==1?L"disable":action==2?L"white":L"auto"});
    Store db(HKEY_CURRENT_USER);
    Snapshot snap{db.get(state,p.name),db.get(p.slot),shell(p),progId(p),{}};
    Str text=L"当前提供器（x64）   "+label(snap.resolved)+L"\r\n";
    text+=L"当前用户缩略图槽位   "+show(snap.current)+L"\r\n";
    try{
        if(snap.receipt){
            auto r=unpack(*snap.receipt,p);
            text+=L"已选操作   "+modeText(r.mode)+L"\r\n原提供器   "+label(r.priorShell)+
                  L"\r\n恢复目标   "+show(r.previous)+L"\r\n";
            if(!r.previous)text+=L"恢复时移除用户覆盖，按届时系统关联选择。\r\n";
            if(_wcsicmp(snap.resolved.c_str(),cls(r.mode).c_str()))
                text+=L"尚未确认 Shell 使用 Facet。\r\n";
        }else text+=L"未保存接管记录。原提供器以接管时的查询为准。\r\n";
        if(cmd.mode){checkClass(cmd.mode);snap.dll=location();}
        bool changed=change(db,cmd,snap.dll,snap.resolved);
        if(cmd.status)text+=L"\r\n选择上方操作以预演。";
        else if(!changed)text+=L"\r\n无需变更。";
        else{
            text+=L"\r\n预演   ."+p.name+L"  →  "+modeText(cmd.mode);
            if(cmd.mode)text+=L"\r\n组件   "+snap.dll;
            else if(snap.receipt){
                auto r=unpack(*snap.receipt,p);
                text+=L"\\r\\n"+(r.previous?L"还原用户槽位   "+show(r.previous):Str(L"移除用户覆盖，使用届时系统设置"));
            }
            pending=Preview{cmd,snap};
            EnableWindow(GetDlgItem(w,applyButton),TRUE);
        }
    }catch(const std::exception& e){
        text+=L"\r\n已停止。请检查组件、安装位置和原有配置。\r\n";
        text+=safe(Str(e.what(),e.what()+strlen(e.what())));
    }
    require(SetDlgItemTextW(w,details,text.c_str())!=FALSE,"preview");
}
void applyPreview(HWND w){
    if(!pending)return;
    auto before=*pending;
    pending.reset();
    auto& c=before.command;
    Str message=L"仅更改当前用户的 ."+c.p.name+L" 缩略图。\n\n当前   "+
        label(before.snapshot.resolved)+L"\n操作   "+modeText(c.mode)+
        L"\n\n不更改打开方式，不卸载其他工具。确认应用吗？";
    if(!c.mode&&before.snapshot.receipt){
        auto r=unpack(*before.snapshot.receipt,c.p);
        message=L"恢复方式   "+(r.previous?show(r.previous):Str(L"移除覆盖，使用届时系统设置"))+
                L"\\n接管前   "+label(r.priorShell)+L"\\n"+message;
    }
    if(MessageBoxW(w,message.c_str(),L"Facet · 确认变更",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
    ordinaryUser();
    auto dll=c.mode?location():Str{};
    if(c.mode)checkClass(c.mode);
    auto resolved=shell(c.p),prog=progId(c.p);
    Store db(HKEY_CURRENT_USER);db.begin();
    require(confirmed(db,before,true,resolved,prog,dll),"stale");
    db.commit();
    SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
    MessageBoxW(w,L"配置已提交。请复查状态，已有缩略图可能仍在缓存中。",L"Facet",MB_OK);
}
INT_PTR CALLBACK dialog(HWND w,UINT msg,WPARAM wp,LPARAM)try{
    if(msg==WM_INITDIALOG){
        item(w,formatBox,L"FBX");item(w,formatBox,L"STL");
        SendDlgItemMessageW(w,formatBox,CB_SETCURSEL,0,0);
        actions(w);previewChange(w);return TRUE;
    }
    if(msg==WM_CLOSE||(msg==WM_COMMAND&&LOWORD(wp)==IDCANCEL)){
        EndDialog(w,0);return TRUE;
    }
    if(msg!=WM_COMMAND)return FALSE;
    auto id=LOWORD(wp);
    if(HIWORD(wp)==CBN_SELCHANGE&&(id==formatBox||id==actionBox)){
        if(id==formatBox)actions(w);
    }else if(id==applyButton&&HIWORD(wp)==BN_CLICKED){
        applyPreview(w);actions(w);
    }else if(id!=refresh)return FALSE;
    previewChange(w);return TRUE;
}catch(...){
    pending.reset();EnableWindow(GetDlgItem(w,applyButton),FALSE);
    SetDlgItemTextW(w,details,L"无法完成操作。请使用普通用户权限，检查配置是否已变化，再刷新状态。");
    return TRUE;
}
}
int WINAPI wWinMain(HINSTANCE app,HINSTANCE,PWSTR,int){
    return DialogBoxParamW(app,MAKEINTRESOURCEW(103),nullptr,dialog,0)==-1?1:0;
}
