#pragma once
#include "manage.h"
namespace manage {
// Display hint only. Never load or follow a third-party server path.
inline const Str spaceId=L"{BF2644DF-AE9C-4524-8BFD-2D531B837E97}";
inline bool sameAscii(Str a,Str b){
    auto fold=[](Str& s){for(auto& c:s)if(c>=L'A'&&c<=L'Z')c+=32;};
    fold(a);fold(b);return a==b;
}
inline bool spaceProvider(const Str& id,Str path){
    if(path.size()>1&&path.front()==L'"'&&path.back()==L'"')path=path.substr(1,path.size()-2);
    auto sep=path.find_last_of(L"\\/");
    return sameAscii(id,spaceId)&&sameAscii(path.substr(sep==Str::npos?0:sep+1),
                                           L"space_thumbnails_windows_dll.dll");
}
struct Snapshot {
    Maybe receipt,current;
    Str resolved,prog,dll;
    bool operator==(const Snapshot& other)const{
        return receipt==other.receipt&&current==other.current&&resolved==other.resolved&&
               prog==other.prog&&dll==other.dll;
    }
};
struct Preview {
    Command command;
    Snapshot snapshot;
};
// The GUI may commit only the exact preview it showed. Check user values
// again inside the transaction, including the original receipt on mode changes.
inline bool confirmed(Registry& db,const Preview& before,bool consent,const Str& resolved,
                      const Str& prog,const Str& dll){
    if(!consent)return false;
    auto cmd=before.command;
    require(!cmd.apply&&!cmd.status&&(cmd.mode==0||cmd.p.valid(cmd.mode)),"invalid preview");
    Snapshot now{db.get(state,cmd.p.name),db.get(cmd.p.slot),resolved,prog,dll};
    require(before.snapshot==now,"changed after preview");
    cmd.apply=true;
    return change(db,cmd,dll,resolved);
}
inline Str modeText(unsigned mode){
    switch(mode){
    case 1:return L"启用 Facet · 内嵌材质（外链用白模）";
    case 2:case 3:return L"启用 Facet · 白模";
    default:return L"关闭 Facet · 恢复原设置";
    }
}
}
