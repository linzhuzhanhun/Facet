#pragma once
#include "new_file.h"
#include "reference_mode.h"
#include "length_units.h"
#include <cstdlib>
#include <fstream>
#include <string>

namespace prefs {
namespace fs=std::filesystem;
struct Values {
    bool codex=true,seen=false,statsA=true,statsB=true;
    lengths::Units units;
    Reference human=Reference::World;
    bool grid=true;
    int spacing=0;
    bool& stats(){return codex?statsA:statsB;}
    std::string legacy()const{
        return std::string("Facet UI 1\nlayout=")+(codex?"A":"B")+"\nseen="+(seen?"1":"0")+
               "\nA.stats="+(statsA?"1":"0")+"\nB.stats="+(statsB?"1":"0")+"\n";
    }
    std::string previousFormat()const{
        return legacy()+"reference="+(human==Reference::World?"world":human==Reference::Beside?"beside":"off")+"\n";
    }
    std::string gridFormat()const{
        return previousFormat()+"grid="+(grid?"1":"0")+"\nspacing="+std::to_string(spacing)+"\n";
    }
    std::string encode()const{
        return gridFormat()+"units="+std::to_string(units.display)+","+std::to_string(units.assumed)+"\n";
    }
    static bool decode(const std::string& data,Values& out){
        // Migrate the former HUD slot without changing layout or grid preferences.
        if(auto pos=data.find("\nreference=screen\n");pos!=std::string::npos){
            auto migrated=data;
            migrated.replace(pos+11,6,"beside");
            return decode(migrated,out);
        }
        if(auto pos=data.find("\nunits=");pos!=std::string::npos){
            if(pos+11!=data.size()||data[pos+8]!=','||data.back()!='\n')return false;
            int a=data[pos+7]-'0',b=data[pos+9]-'0';
            Values v;
            if(a<0||b<0||a>=lengths::count||b>=lengths::count||
               !decode(data.substr(0,pos+1),v)||data.substr(0,pos+1)!=v.gridFormat())return false;
            v.units={a,b};out=v;return true;
        }
        // Recognize only canonical records including the 16 legacy variants. Never partly apply a broken file.
        for(unsigned i=0;i<16;++i){
            Values v{bool(i&1),bool(i&2),bool(i&4),bool(i&8)};
            if(v.legacy()==data){out=v;return true;}
            for(auto mode:{Reference::World,Reference::Off,Reference::Beside}){
                v.human=mode;
                if(v.previousFormat()==data){out=v;return true;}
                for(int i=0;i<6;i++){
                    auto choice=v;
                    choice.grid=i<3;choice.spacing=i%3;
                    if(choice.gridFormat()==data){out=choice;return true;}
                }
            }
        }
        return false;
    }
};
inline fs::path directory(){
#ifdef _WIN32
    const auto* path=_wgetenv(L"APPDATA");
    fs::path base=path?path:L"";
#else
    auto* xdg=std::getenv("XDG_CONFIG_HOME");
    auto* home=std::getenv("HOME");
    fs::path base=xdg&&*xdg?fs::path(xdg):home&&*home?fs::path(home)/".config":fs::path{};
#endif
    if(!base.is_absolute())return {};
    return base/"Facet";
}
struct Store {
    Values current;
    bool blocked=false;
private:
    fs::path dir,file;
    std::string previous,last;
    // Reject links, devices, unrelated content and concurrent changes.
    bool read(std::string& bytes)const{
        if(dir.empty()||fs::is_symlink(dir))return false;
        auto status=fs::symlink_status(file);
        if(status.type()==fs::file_type::not_found){bytes.clear();return true;}
        if(!fs::is_regular_file(status)||fs::hard_link_count(file)!=1)return false;
        std::ifstream in(file,std::ios::binary);
        char buf[128];
        in.read(buf,sizeof buf);
        if(!in.eof()||in.bad()||!in.gcount())return false;
        bytes.assign(buf,size_t(in.gcount()));
        return true;
    }
    bool write(const std::string& data){
        fs::create_directories(dir);
        std::string now;
        if(!read(now)||now!=previous)return false;
        auto tmp=dir/"ui-v1.tmp";
        auto fp=output::createNew(tmp);
        if(!fp)return false;
        bool ok=std::fwrite(data.data(),1,data.size(),fp)==data.size();
        if(std::fclose(fp))ok=false;
        std::error_code ec;
        try {
            if(ok&&read(now)&&now==previous){
                if(previous.empty()){
                    fs::create_hard_link(tmp,file,ec);
                    if(!ec){fs::remove(tmp,ec);return !ec;}
                }else{
                    fs::rename(tmp,file,ec);
                    if(!ec)return true;
                }
            }
        }catch(...){}
        fs::remove(tmp,ec);
        return false;
    }
public:
    explicit Store(bool enabled=true){
        if(!enabled){blocked=true;return;}
        try {
            dir=directory();file=dir/"ui-v1.ini";
            blocked=!read(previous)||(!previous.empty()&&!Values::decode(previous,current));
        }catch(...){blocked=true;}
        last=current.encode();
    }
    void flush(){
        if(blocked)return;
        auto data=current.encode();
        if(data==last)return;
        try{
            if(write(data)){last=previous=data;return;}
        }catch(...){}
        blocked=true;
    }
};
}
