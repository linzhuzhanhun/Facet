#pragma once
#include "../commands.h"
#include "sample.h"
#include "../transform/project_ui.h"

namespace motion {
inline const char *help=zh::add("空格 播放或暂停    上下 逐帧    PgUp / PgDn 换片段    拖动定位    Home 返回静态"),
    *keys=zh::add("空格 播放/停   上下 逐帧   PgUp/Dn 换段   Home 静态"),
    *locked=zh::add("动画预览中，按 Home 返回静态后再变换、保存项目或生成缩略图"),
    *idle=zh::add("空格 动画"), *running=zh::add("播放"), *paused=zh::add("暂停"),
    *status=zh::add("%s   %i / %i    %.3f / %.3f 秒"),
    *errors[]={ "",zh::add("动画超出预览资源限制"),
        zh::add("动画暂不支持此变形器、实例、约束或可见性与朝向变化"),
        zh::add("片段时间无效或没有帧率，无法定位"),
        zh::add("动画求值失败或内存超限，保留原画面"),
        zh::add("蒙皮数据或坐标异常，保留原画面") };
struct Player {
    Issue support,error=Issue::None;
    bool active=false,playing=false,drag=false;
    double noticeUntil=0;
    size_t clip=0;
    double time=0;
    std::vector<Point> scratch;
    joints::Rig rig;
    std::vector<Point> nextOrigins,origins,nextNormals,sourceNormals;
    Player():support(Issue::None) {}
    explicit Player(const Scene& s):support(inspect(s)),rig(skeleton(s)) {}

    // Keep normalization fixed across frames. Validate before committing any points.
    bool publish(View& view,const Bounds& base,const std::vector<Point>& points) {
        auto c=base.center();
        Point lo=points.front(),hi=lo;
        for(auto p:points) {
            double extent=std::max({std::abs(p.x-c.x),std::abs(p.y-c.y),std::abs(p.z-c.z)});
            if(!(extent/base.span<=1e6)) return false;
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        for(size_t i=0;i<points.size();i++) {
            auto p=points[i];
            view.points[i]={float((p.x-c.x)/base.span),float((p.y-c.y)/base.span),float((p.z-c.z)/base.span)};
        }
        view.bounds.lo=lo;view.bounds.hi=hi;
        return true;
    }
    void poll(const Scene& s,View& view,placement::Editor& e) {
        if(!s.clips || support!=Issue::None || !e.canThumbnail()) return;
        pollTimeline(s,[&](size_t i){return range(s,i);},[&](size_t next,double t){
            auto status=sample(s,next,t,scratch,&rig,&nextOrigins,&nextNormals);
            if(status==Issue::None && !publish(view,e.original,scratch)) return Issue::Invalid;
            if(status==Issue::None){origins.swap(nextOrigins);sourceNormals.swap(nextNormals);}
            return status;
        },[&]{publish(view,e.original,s.corners);},true);
        if(active)e.panel=false;
    }
    template<class RangeFn,class Evaluate,class Reset>
    void pollTimeline(const Scene& s,RangeFn interval,Evaluate evaluate,Reset reset,bool placement=false) {
        if(!s.clips)return;
        if(actions::pressed(actions::rest)) {
            if(active) reset();
            active=playing=drag=false;error=Issue::None;clip=0;noticeUntil=0;
            return;
        }
        if(placement && active && (IsKeyPressed(KEY_G) || IsKeyPressed(KEY_R) || IsKeyPressed(KEY_S) ||
            IsKeyPressed(KEY_F8) || IsKeyPressed(KEY_F9) || IsKeyPressed(KEY_N) ||
            ((IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) &&
                (IsKeyPressed(KEY_E) || IsKeyPressed(KEY_L))))) noticeUntil=GetTime()+3;
        auto mouse=GetMousePosition();
        if(IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) drag=false;
        if(active && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
           CheckCollisionPointRec(mouse,{12,579,936,21})) drag=true;
        int change=int(IsKeyPressed(KEY_PAGE_DOWN))-int(IsKeyPressed(KEY_PAGE_UP));
        int step=int(IsKeyPressed(KEY_UP))-int(IsKeyPressed(KEY_DOWN));
        bool toggle=actions::pressed(actions::play);
        if(!playing && !toggle && !step && !change && !drag) return;
        auto next=(clip+s.clips+change)%s.clips;
        auto r=interval(next);
        double t=active && !change?time:r.start;
        if(change || step || drag) playing=false;
        if(!(r.end>r.start) || (step && !(r.fps>0 && std::isfinite(r.fps)))) {
            error=Issue::Time;playing=false;return;
        }
        if(drag) t=r.start+std::clamp((mouse.x-16.)/928.,0.,1.)*(r.end-r.start);
        else if(step) t+=step/r.fps;
        else if(toggle) {
            playing=!playing;
            if(playing && t>=r.end) t=r.start;
        } else if(playing) t+=GetFrameTime();
        t=std::clamp(t,r.start,r.end);
        if(t>=r.end) playing=false;
        try {
            error=evaluate(next,t);
        } catch(const std::bad_alloc&) {error=Issue::Evaluate;}
        if(error!=Issue::None) {playing=drag=false;return;}
        clip=next;time=t;active=true;
    }
    void draw(const Scene& s,const placement::Editor& e) const {
        if(!s.clips || !e.canThumbnail()) return;
        drawTimeline(s,[&](size_t i){return range(s,i);},e.panel,true);
    }
    template<class RangeFn>
    void drawTimeline(const Scene& s,RangeFn interval,bool panel=false,bool placement=false) const {
        if(!s.clips)return;
        auto problem=support!=Issue::None?support:error;
        if(problem!=Issue::None) {
            DrawRectangle(12,186,750,28,ui::panel);
            ui::text(errors[int(problem)],20,191,16,ORANGE);
        }
        if(active && problem==Issue::None && GetTime()<noticeUntil)
            ui::text(locked,20,128,16,ORANGE,630);
        if(!active) {
            if(!panel && support==Issue::None) {
                DrawRectangle(743,560,217,40,ui::panel);
                ui::text(idle,772,571,16,ui::accent);
            }
            return;
        }
        auto r=interval(clip);
        DrawRectangle(0,552,960,48,ui::panel);
        ui::text(TextFormat(status,playing?running:paused,int(clip+1),int(s.clips),time-r.start,r.end-r.start),
                 16,558,16,ui::accent,275);
        ui::text(s.actions[clip].name,300,558,16,RAYWHITE,165);
        ui::text(keys,470,558,14,LIGHTGRAY,478);
        DrawRectangle(16,586,928,4,GRAY);
        int x=int(928*(time-r.start)/(r.end-r.start));
        DrawRectangle(16,586,x,4,ui::accent);
        DrawCircle(16+x,588,6,ui::accent);
    }
};
}
