#pragma once
#include "project.h"
#include "panel.h"
namespace placement::project {
inline auto hint=zh::add("Ctrl+S 另存项目   Ctrl+L 载入本次或首份   可拖入 .facet"),
    need=zh::add("请先打开对应 FBX，再拖入 .facet 项目"),
    busy=zh::add("请先确认或取消当前变换"),
    mismatch=zh::add("项目缺失、版本或源信息不符、内容无效"),
    badSource=zh::add("源文件已变更、不可读、链接或超过 256 MiB"),
    failed=zh::add("无法另存项目，请检查目录权限或编号上限"),
    saved=zh::add("已另存预览项目，同目录 "),loaded=zh::add("已载入预览，可撤销 ");
struct Session {
    fs::path source,last;
    Identity id;
    std::string notice;
    double until=0;
    explicit Session(const std::string& name):source(fs::absolute(fs::u8path(name))),id(identify(source)) {}
    fs::path candidate()const{
        if(!last.empty())return last;
        auto path=source;path+=".facet";return path;
    }
    bool available()const{
        std::error_code ec;
        return fs::is_regular_file(candidate(),ec);
    }
    void run(Editor& e,const Scene& scene,View& view,Controls& ctl,bool writing,fs::path file={}) {
        until=GetTime()+6;
        if(e.op!=Idle) {notice=busy;return;}
        try {
            if(!(id==identify(source))) throw Error::Source;
            auto prefix=header(source,id,scene.metersPerUnit.value_or(0),e.original);
            if(writing) {
                file=save(source,encode(prefix,e.history.current,e.original.span));
            } else {
                if(file.empty())file=candidate();
                auto p=read(file,prefix,e.original.span);
                e.history.commit(p);
                e.apply(scene,view,p);
                ctl.uv=ctl.maps=ctl.inspect=false;e.panel=true;
            }
            last=file;
            notice=std::string(writing?saved:loaded)+file.filename().u8string();
        } catch(Error err) {notice=err==Error::Source?badSource:err==Error::Write?failed:mismatch;}
          catch(...) {notice=writing?failed:mismatch;}
    }
    bool poll(Editor& e,const Scene& s,View& v,Controls& c) {
        bool write=actions::pressed(actions::save);
        if(!write && !actions::pressed(actions::load)) return false;
        run(e,s,v,c,write);return true;
    }
    void draw(const Editor& e) const {
        if(e.panel && e.op==Idle) { DrawRectangle(485,560,475,40,ui::panel);ui::text(hint,490,570,14,ui::accent,465); }
        if(GetTime()<until) {
            DrawRectangle(10,128,625,32,ui::panel);
            ui::text(notice,18,134,16,ORANGE,605);
        }
    }
};
}
