#pragma once
#include "static.h"
namespace placement::fbxsave {
inline const char *guide=zh::add("Ctrl+E 另存单网格 FBX"),
    *done=zh::add("已核验并另存 FBX  "),
    *confirm=zh::add("请先完成并确认变换"),
    *fail=zh::add("写入或落盘核验失败，请检查目录与输出"),
    *errors[]={zh::add("仅限静态单网格，ASCII 7400 需无变换，二进制 7400 或 7500 需已有对应字段"),
              zh::add("源已变更、不可读或超过 16 MiB"),
              zh::add("回读核验未通过，未写出"),
              zh::add("目标文件已存在，未覆盖"),fail,
              zh::add("组合后存在剪切或无法精确重建，未另存。请尝试等比缩放")};
inline bool poll(project::Session& session,const Editor& e) {
    if(!actions::pressed(actions::exportCopy)) return false;
    session.until=GetTime()+7;
    if(e.op!=Idle || !e.changed()) {session.notice=confirm;return true;}
    try {
        auto file=save(session.source,session.id,e.original,e.history.current);
        session.notice=std::string(done)+file.filename().u8string();
    } catch(Issue issue) {session.notice=errors[int(issue)];}
      catch(...) {session.notice=fail;}
    return true;
}
inline void draw(const Editor& e) {
    if(e.panel && e.op==Idle) {
        DrawRectangle(652,444,288,25,ui::panel);
        ui::text(guide,655,448,15,ui::accent,280);
    }
}
}
