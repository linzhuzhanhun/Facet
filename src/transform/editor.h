#pragma once
#include "../commands.h"
#include "core.h"
#include "../view.h"

namespace placement {
enum Op {Idle,Move,Turn,Size};
struct Editor {
    Bounds original;
    History history;
    Pose shown;
    Op op=Idle;
    bool panel=false,absolute=false,invalid=false;
    int constraint=-1;
    Vector2 start{};
    std::string number;
    explicit Editor(const Scene& s):original(s) {}
    ~Editor(){if(op!=Idle) SetExitKey(KEY_ESCAPE);}
    bool changed() const {return !(shown==Pose{});}
    bool canBegin(const Controls& ctl) const {return op==Idle && !ctl.maps && !ctl.uv;}
    bool canThumbnail() const {return op==Idle && !changed();}
    void apply(const Scene& scene,View& view,Pose p) {
        if(shown==p) return;
        Map transform(p,original.center());
        Vec low{},high{};
        for(size_t i=0;i<scene.corners.size();++i) {
            auto v=transform.relative(scene.corners[i]);
            if(!i) low=high=v;
            for(int c=0;c<3;++c) {low[c]=std::min(low[c],v[c]);high[c]=std::max(high[c],v[c]);}
            view.points[i]={float(v[0]/original.span),float(v[1]/original.span),float(v[2]/original.span)};
        }
        // Preserve the original viewport unit. Bounds describe transformed geometry.
        auto o=original.center();
        view.bounds.lo={o.x+low[0],o.y+low[1],o.z+low[2]};
        view.bounds.hi={o.x+high[0],o.y+high[1],o.z+high[2]};
        if(p==Pose{}) view.bounds=original;
        shown=p;
    }
    void focus(Controls& ctl,const View& view) const {
        auto a=original.center(),b=view.bounds.center();
        auto& box=view.bounds;
        auto span=std::max({box.hi.x-box.lo.x,box.height(),box.hi.z-box.lo.z});
        ctl.target={float((b.x-a.x)/original.span),float((b.y-a.y)/original.span),float((b.z-a.z)/original.span)};
        ctl.radius=std::max(.06f,float(2.65*span/original.span));
    }
    void begin(Op action,int field=-1) {
        op=action;constraint=field;absolute=field>=0;invalid=false;
        start=GetMousePosition();number.clear();SetExitKey(KEY_NULL);
    }
    void end() {
        op=Idle;invalid=false;number.clear();absolute=false;constraint=-1;
        SetExitKey(KEY_ESCAPE);
    }
    bool evaluate(Pose& p,const Controls& ctl) const {
        p=history.current;
        auto m=GetMousePosition();
        double dx=m.x-start.x,dy=start.y-m.y,v=0;
        bool typed=!number.empty();
        if(typed && !parse(number,v)) return false;
        int k=constraint;
        if(absolute) {
            if(!typed) return false;
            (op==Move?p.position:op==Turn?p.degrees:p.scale)[k]=v;
        } else if(op==Move) {
            auto dir=ctl.direction();
            Vector3 right{cosf(ctl.yaw),0,-sinf(ctl.yaw)},up=Vector3CrossProduct(dir,right);
            double unit=2*ctl.radius*std::tan(21*rad)*original.span/600;
            Vec u{up.x,up.y,up.z},r{right.x,right.y,right.z};
            if(k<0) {
                if(typed) return false;
                for(int i=0;i<3;++i) p.position[i]+=unit*(dx*r[i]+dy*u[i]);
            } else {
                double length=std::hypot(r[k],u[k]);
                p.position[k]+=typed?v:unit*(length>.02?(dx*r[k]+dy*u[k])/length:dx);
            }
        } else if(op==Turn) {
            auto a=Vector3Normalize(ctl.direction());
            double angle=typed?v:dx*.5;
            if(std::abs(angle)>360000) return false;
            p.degrees=worldTurn(p.degrees,k>=0?axis(k):Vec{a.x,a.y,a.z},angle);
        } else {
            double factor=typed?v:std::exp((dx+dy)*.006);
            for(int i=0;i<3;++i) if(k<0 || k==i) p.scale[i]*=factor;
        }
        return valid(p,original.span);
    }
    // Returns true when the model editor consumes camera/viewer input this frame.
    bool poll(const Scene& scene,View& view,Controls& ctl) {
        bool click=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        auto m=GetMousePosition();
        if(op!=Idle) {
            if(IsKeyPressed(KEY_ESCAPE) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
                apply(scene,view,history.current);end();return true;
            }
            if(!absolute) for(int i=0;i<3;++i) if(IsKeyPressed(KEY_X+i)) constraint=i==constraint?-1:i;
            for(int c=GetCharPressed();c;c=GetCharPressed())
                if(((c>='0' && c<='9') || c=='-' || c=='.') && number.size()<17) number+=char(c);
            if(IsKeyPressed(KEY_BACKSPACE) && !number.empty()) number.pop_back();
            Pose next;
            invalid=!evaluate(next,ctl);
            apply(scene,view,invalid?history.current:next);
            if(!invalid && (click || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER))) {
                history.commit(shown);end();
            }
            return true;
        }
        if(actions::pressed(actions::panel)) {
            panel=!panel;
            if(panel) ctl.maps=ctl.uv=ctl.inspect=false;
            return true;
        }
        bool undo=actions::pressed(actions::undo);
        if(undo) {history.back();apply(scene,view,history.current);return true;}
        if(ctl.maps || ctl.uv || ctl.inspect) panel=false;
        if(!canBegin(ctl)) return false;
        if(panel && click && m.x>=646 && m.x<946 && m.y>=58 && m.y<503) {
            for(int row=0;row<3;++row) for(int col=0;col<3;++col)
                if(CheckCollisionPointRec(m,{float(654+96*col),float(132+68*row),92,31}))
                    begin(Op(row+1),col);
            if(m.y>=409 && m.y<441) {
                if(m.x<796) history.commit(Pose{});else history.back();
                apply(scene,view,history.current);
            }
            return true;
        }
        if(actions::pressed(actions::move)) begin(Move);
        else if(actions::pressed(actions::rotate)) begin(Turn);
        else if(actions::pressed(actions::scale)) begin(Size);
        return op!=Idle;
    }
};
}
