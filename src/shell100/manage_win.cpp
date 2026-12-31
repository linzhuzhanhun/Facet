#include "store_win.h"
namespace {
Str report(const Paths& p){
    Store user(HKEY_CURRENT_USER),machine(HKEY_LOCAL_MACHINE),merged(HKEY_CLASSES_ROOT);
    auto effective=association(L"."+p.name,ASSOCSTR_SHELLEXTENSION);
    auto prog=association(L"."+p.name,ASSOCSTR_PROGID);
    wprintf(L".%ls  x64\nHKCU  %ls\nHKLM  %ls\nHKCR  %ls\nProgID  %ls\nShell  %ls\n",
        p.name.c_str(),show(user.get(p.slot)).c_str(),show(machine.get(p.slot)).c_str(),
        show(merged.get(p.slot.substr(classes.size()))).c_str(),safe(prog).c_str(),safe(effective).c_str());
    // A ProgID may be shared by multiple extensions. Inspect only, never retarget it.
    if(!prog.empty()&&prog.size()<=128&&prog.find_first_not_of(
        L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-")==Str::npos){
        auto link=prog+L"\\ShellEx\\"+iid;
        wprintf(L"ProgID HKCU %ls  HKLM %ls  HKCR %ls\n",
            show(user.get(classes+link)).c_str(),show(machine.get(classes+link)).c_str(),
            show(merged.get(link)).c_str());
    }
    if(auto saved=user.get(state,p.name)){
        auto r=unpack(*saved,p);
        wprintf(L"Facet %ls  原 HKCU %ls  接管前 Shell %ls\n",r.mode==1?L"材质":L"白模",
            show(r.previous).c_str(),safe(r.priorShell).c_str());
        if(effective.empty()||_wcsicmp(effective.c_str(),cls(r.mode).c_str()))
            wprintf(L"注意：Shell 查询未确认 Facet 生效。\n");
    }
    return effective;
}
}
int wmain(int argc,wchar_t** argv)try{
    using namespace manage;
    _setmode(_fileno(stdout),_O_U8TEXT);
    if(argc<2||argc>4){
        wprintf(L"FacetThumbCtl fbx|stl [status|auto|white|disable] [--dry-run|--apply]\n"
                L"默认只读。auto 仅 FBX。disable 恢复原缩略图提供器。\n");
        return argc==1?0:2;
    }
    auto cmd=parse(std::vector<Str>(argv+1,argv+argc));
    auto resolved=report(cmd.p);
    auto dll=cmd.mode?location():Str{};
    if(cmd.mode){
        checkClass(cmd.mode);
        wprintf(L"目标 %ls  %ls\n",cls(cmd.mode).c_str(),dll.c_str());
    }
    Store db(HKEY_CURRENT_USER);
    if(cmd.apply){
        ordinaryUser();
        db.begin();
    }
    bool changed=change(db,cmd,dll,resolved);
    if(!changed){wprintf(L"只读检查完成，无需变更。\n");return 0;}
    if(!cmd.apply){wprintf(L"仅预演，未写入。实际执行需显式 --apply。\n");return 0;}
    db.commit();
    wprintf(L"当前用户事务已提交，仅更新缩略图。\n");
    SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
    try{report(cmd.p);}
    catch(const std::exception&){
        wprintf(L"已提交，但状态复查失败，请先查询 status。\n");
        return 3;
    }
    return 0;
}catch(const std::exception& e){
    fprintf(stderr,"FacetThumbCtl: %s\n",e.what());return 1;
}
