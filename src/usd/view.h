#pragma once
#include "model.h"
#include "../static3d/view.h"

#ifdef FACET_OPENUSD
#include "queue.h"
#include "textures.h"
#include "pick.h"
#include "density.h"
#include "../static3d/effects.h"
#endif
namespace usd {
inline bool accepts(const std::string& ext) {
    return ext==".usd" || ext==".usda" || ext==".usdc" || ext==".usdz";
}
#ifndef FACET_OPENUSD
inline const char* disabled=zh::add("此版本未启用 OpenUSD，请使用启用本地 USD 读取的版本");
inline const char* message(const std::exception&) {return disabled;}
struct View {
    explicit View(const std::string&) {throw Error(Issue::Guard);}
    Font font() const {return {};}
    void draw(const Controls&,bool) {}
    void pauseRequests() {}
};
struct Loader {
    uint64_t ticket=0;
    void cancel() {}
    bool start(const std::string&,bool) {throw Error(Issue::Guard);}
    std::unique_ptr<View> finish() {throw Error(Issue::Guard);}
    std::string poll() {return {};}
};
inline const char* loading=disabled;
#else
inline const char* loading=zh::add("正在打开 USD…");
inline const char* errors[]={
    zh::add("USD 数据量、层级或时间超限"),zh::add("贴图缺失、外部资源、载荷或无法解析的组合"),
    zh::add("USD 读取失败，请检查本地文件、网格属性和运行库"),
    zh::add("本地 USD 隔离读取不可用"),zh::add("没有可见的 USD 几何"),
    zh::add("面退化、自交、不共面或超过 128 个角点"),
    zh::add("仅支持开放或周期线性 BasisCurves"),
    zh::add("读取进程已停止或超时，仅可查看缓存。请重新打开文件"),
    zh::add("USDZ 结构、校验或资源不支持，仅接受单根层与包内 PNG/JPEG"),
    zh::add("USDZ 图像损坏或数据不完整"),zh::add("USDZ 图像格式不支持，请使用非交错 8 位 PNG 或灰度、三色 JPEG"),
    zh::add("材质面集重叠、越界、分区不全或不支持动态面集"),
    zh::add("USDZ 包内找不到引用的贴图")};
inline const char* message(const std::exception& e) {
    auto detail=dynamic_cast<const Error*>(&e);
    return errors[detail?int(detail->issue)-10:2];
}
inline const char *packageHint=zh::add("左键选面   R 绑定"),
    *absoluteTitle=zh::add("寻址前纹素密度  px/m"),
    *jumpDensity=zh::add("K 最低密度    L 最高密度"),
    *heatTitle=zh::add("相对面积倍数（非角度畸变）"),
    *invalidArea=zh::add("未知或退化"),
    *picked=zh::add("源面 #%u   组内 %u 面 / %u 三角形   %u 条记录   R 原图与通道    U 原始 UV    J 面积    Y 密度"),
    *relativeTitle=zh::add("原始 UV 面积 / 世界面积"),
    *relativeArea=zh::add("相对范围均值  %.5g 倍"),
    *badArea=zh::add("面积退化或无法计算"),
    *exclusions=zh::add("均值排除 %i 个无效面"),
    *jumpArea=zh::add("K 最低比值    L 最高比值"),
    *noDensity=zh::add("无单一绑定，仅比较面积"),
    *noScale=zh::add("单位未知，仅比较面积"),
    *noResolution=zh::add("贴图分辨率未知"),
    *imageScale=zh::add("变换后密度    %u × %u"),
    *perMeter=zh::add("%.6g px/m"),
    *badDensity=zh::add("映射退化或密度不可用"),
    *preWrap=zh::add("寻址前，按面积折算"),
    *quality=zh::add("三角形    超出单位格 %i（可能平铺）    退化 %i    重叠 %i %s    左键选面    D 下一提示"),
    *limited=zh::add("（超预算，重叠未查完）"),
    *multiple=zh::add("命中 %i 面，请从模型选择"),
    *missUV=zh::add("未命中，保留原选择"),
    *triLabel=zh::add("网格三角形 #%i"),
    *tile=zh::add("超出单位格"),*flatUV=zh::add("零面积"),*overUV=zh::add("与其他面重叠"),
    *uvScope=zh::add("选中组原始 UV    G 切换整件 st    橙色为命中三角形"),
    *uvObject=zh::add("当前网格 st    G 返回选中组"),
    *noMapping=zh::add("无法核实绑定 UV，按 G 查看网格 st"),
    *stats=zh::add("OpenUSD    网格 %u    实例节点 %u    隐藏网格 %u    面 %u    三角面 %i"),
    *metrics=zh::add("源朝上轴 %s    视口 +Y    %s    控制网格 %u    其他类型 %u"),
    *unit=zh::add("每单位 %.7g 米"), *unknown=zh::add("未知"), *noUnit=zh::add("单位未声明"),
    *tree=zh::add("层级    PgUp / PgDn"),*uvLabel=zh::add("st 坐标    方框为 0 到 1"),
    *notice=zh::add("静态默认值    不细分、不计算材质"),
    *run=zh::add("播放"),*pause=zh::add("暂停"),
    *status=zh::add("%s    时码 %.9g    已过 %.5g 秒    范围 %.9g ~ %.9g    每秒 %.6g 时码    采样 %i"),
    *waiting=zh::add("正在读取时码 %.9g"),
    *failed=zh::add("时码 %.9g 失败，保留上一帧    %s"),
    *empty=zh::add("当前时码无可见几何"),
    *fx=zh::add("P 粒子 %i  %s   -/+ %i px    C 线性曲线 %i  %s"),
    *shown=zh::add("显示"),*hidden=zh::add("隐藏"),
    *hints=zh::add("空格 播放暂停    [ ] 逐采样    拖动时间轴    F 聚焦    V 显示色    U 坐标    N 法线    I 层级"),
    *guide=zh::add("F 聚焦    Z 线框    V 显示色    U 查看 st    N 法线色    I 层级"),
    *noNormal=zh::add("没有源法线"),*noColor=zh::add("没有源显示色");
inline Scene names(const Model& model) {Scene s;s.hierarchy=model.paths;return s;}
struct View {
    Queue& queue;
    std::shared_ptr<Session> session;
    uint64_t pending=0;
    double started=0,origin=0;
    double current,requested;
    std::shared_ptr<Model> active;
    ui::Labels labels;
    static3d::Cloud unused;
    static3d::Vec low{},high{};
    int page=0,pointSize=5;
    Textures textures;
    Pick hit;
    bool whole=false;
    uvcheck::Report report;
    uvcheck::Distribution distribution;
    int candidates=-1;
    bool heat=false,absolute=false;
    double px(double ratio) const {
        if(whole || hit.link<0) return 0;
        auto& link=session->links[textures.linkIndex(*session)];
        if(link.image>=session->images.size()) return 0;
        return uvcheck::density({1,ratio},active->meters,link,session->images[link.image]);
    }
    std::vector<double> ratios;
    static Color tint(double v) {
        if(!(v>0) || !std::isfinite(v)) return {166,113,192,255};
        if(v<.5) return {47,96,203,255};
        if(v<.8) return {53,180,219,255};
        if(v<=1.25) return {103,193,144,255};
        if(v<=2) return {244,195,68,255};
        return {223,67,64,255};
    }
    Color faceTint(size_t i) const {
        if(absolute) {
            double d=px(ratios[i]);
            return tint(!d?0:d<16?.4:d<128?.6:d<512?1:d<2048?1.5:3);
        }
        double mean=distribution.sum.ratio();
        return tint(mean?ratios[i]/mean:0);
    }
    void legend() const {
        DrawRectangle(662,269,291,190,ui::panel);
        ui::text(absolute?absoluteTitle:heatTitle,670,277,15,RAYWHITE);
        const double sample[]={.4,.6,1,1.5,3,0};
        const char* bands[]={"< 16","16 - < 128","128 - < 512","512 - < 2048",">= 2048",invalidArea};
        const char* ranges[]={"< 0.5","0.5 - < 0.8","0.8 - 1.25","> 1.25 - 2","> 2",invalidArea};
        for(int i=0;i<6;++i) {
            DrawRectangle(672,305+i*25,21,15,tint(sample[i]));
            ui::text(absolute?bands[i]:ranges[i],704,304+i*25,15,RAYWHITE);
        }
    }
    void prepare(const Model& m) {
        if(!ratios.empty()) return;
        auto& r=m.ranges[hit.part];
        const Link* l=whole || hit.link<0?nullptr:&session->links[textures.linkIndex(*session)];
        bool alt=l && l->slot;
        distribution={};
        ratios.resize(r.end,0);
        if(l && (l->reason || (alt && r.alternate.empty()))) return;
        for(size_t i=r.first;i<r.end;++i) if(whole || hit.includes(m,int(i))) {
            uvcheck::Tri t;
            if(!alt && !(m.corners[m.mesh.triangles[i][0]].flags&2)) continue;
            for(int k=0;k<3;++k) {
                auto j=m.mesh.triangles[i][k];
                auto p=alt?r.alternate[j-r.firstCorner]:m.corners[j].st;
                t[k]={p[0],p[1]};
            }
            auto a=uvcheck::area(m,int(i),t);
            ratios[i]=a.ratio();
            distribution.add(int(i),a);
        }
    }
    void resetUV() {if(absolute) heat=absolute=false;ratios.clear();report={};candidates=-1;}
    void clearPick() {
        if(hit.part>=0) textures.locate(*session,-1);
        hit={};
        whole=false;
        resetUV();
    }
    bool showPoints=true,showCurves=true;
    bool playing=false,dragging=false,framed=false;
    const char* failure=nullptr;
    View(Queue& q,Result r):queue(q),session(std::move(r.session)),current(r.time),requested(current),
            active(std::move(r.frame)),labels(names(*active)) {
        if(!labels.font.texture.id) throw Error(Issue::Invalid);
        focus();
    }
    void focus() {
        if(active->empty()) return;
        low=active->mesh.low;
        high=active->mesh.high;
        framed=true;
    }
    void pauseRequests() {
        playing=dragging=false;
        pending=0;
        requested=current;
        failure=nullptr;
    }
    void seek(double next) {
        if(pending && next==requested) return;
        requested=next;
        failure=nullptr;
        if(next==current) {
            if(pending) queue.discard();
            pending=0;
        } else pending=queue.sample(session,next);
    }
    void poll() {
        if(!session->package.empty() && IsKeyPressed(KEY_R)) {
            if(textures.open) textures.close();
            else textures.open=true;
        }
        if(IsKeyPressed(KEY_I)) textures.close();
        if(actions::formatKey(KEY_P)) showPoints=!showPoints;
        if(actions::formatKey(KEY_C)) showCurves=!showCurves;
        if(IsKeyPressed(KEY_EQUAL)||IsKeyPressed(KEY_KP_ADD)) pointSize=std::min(12,pointSize+1);
        if(IsKeyPressed(KEY_MINUS)||IsKeyPressed(KEY_KP_SUBTRACT)) pointSize=std::max(1,pointSize-1);
        auto& s=*session;
        bool movable=s.animated && s.end>s.begin;
        int step=IsKeyPressed(KEY_RIGHT_BRACKET)-IsKeyPressed(KEY_LEFT_BRACKET);
        if(movable && actions::canvasClick() &&
           CheckCollisionPointRec(GetMousePosition(),{10,541,940,24})) dragging=true;
        // Handle input before taking replies: an already queued obsolete result
        // must not become visible for even one frame.
        if(dragging) {
            playing=false;
            double u=std::clamp((GetMouseX()-16)/928.,0.,1.);
            double t=u==1?s.end:s.begin+(s.end-s.begin)*u;
            if(t!=requested) seek(t);
            if(!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) dragging=false;
        } else if(movable && step) {
            playing=false;
            seek(s.step(requested,step));
        } else if(movable && IsKeyPressed(KEY_SPACE)) {
            if(playing || pending) {
                queue.discard();
                pauseRequests();
            } else {
                playing=true;
                origin=current>=s.end?s.begin:current;
                started=GetTime();
                if(origin!=current) seek(origin);
            }
        }
        if(pending) {
            if(auto r=queue.take();r && r->id==pending && r->session==session) {
                pending=0;
                if(r->error) {
                    playing=false;
                    try {std::rethrow_exception(r->error);}
                    catch(const std::exception& e) {failure=message(e);}
                    catch(...) {failure=errors[2];}
                } else {
                    clearPick();
                    active=std::move(r->frame);
                    current=r->time;
                    if(!framed) focus();
                    if(current>=s.end) playing=false;
                }
            }
        }
        // Backpressure during playback. Never starve the visible frame by
        // superseding an in-flight sample at every screen refresh.
        if(playing && !pending) {
            double next=std::min(s.end,origin+(GetTime()-started)*s.rate);
            if(next>current) seek(next);
        }
        if(actions::pressed(actions::binding(Command::Focus,false))||IsKeyPressed(KEY_KP_DECIMAL)) focus();
    }
    void timeline() const {
        auto& s=*session;
        if(!s.animated) {
            ui::text(notice,16,529,16,LIGHTGRAY);
            ui::text(guide,16,561,17,RAYWHITE);
            return;
        }
        ui::text(TextFormat(status,playing?run:pause,current,(current-s.begin)/s.rate,s.begin,s.end,
                            s.rate,int(s.keys.size())),16,519,16,RAYWHITE,932);
        auto x=[&](double t){return 16+(s.end>s.begin?int(928*((t-s.begin)/(s.end-s.begin))):0);};
        DrawRectangle(16,550,928,4,GRAY);
        DrawRectangle(16,550,x(current)-16,4,ui::accent);
        int last=-1;
        for(double t:s.keys) {
            int px=x(t);
            if(px!=last) DrawRectangle(px,547,1,10,LIGHTGRAY);
            last=px;
        }
        DrawCircle(x(current),552,6,ui::accent);
        ui::text(hints,16,569,16,LIGHTGRAY);
        if(pending) {
            DrawCircle(x(requested),552,4,ORANGE);
            if(!playing) ui::text(TextFormat(waiting,requested),16,485,17,ORANGE);
        }
        if(failure) ui::text(TextFormat(failed,requested,failure),16,485,17,ORANGE,925);
    }
    Font font() const {return labels.font;}
    void select(const Controls& c) {
        if(session->package.empty() || textures.open || dragging || pending || playing) return;
        if(hit.part>=0 && IsKeyPressed(KEY_J)) {heat=absolute || !heat;absolute=false;}
        if(hit.part>=0 && IsKeyPressed(KEY_Y) && px(1)>0) heat=absolute=!absolute;
        if(c.uv && hit.part>=0 && IsKeyPressed(KEY_G)) {whole=!whole;resetUV();}
        auto mouse=GetMousePosition();
        if(c.uv || c.wire || mouse.y<75 || mouse.y>=519 || (c.inspect && mouse.x>=570)
                || !actions::canvasClick()) return;
        auto ray=GetScreenToWorldRay(mouse,c.camera());
        auto o=ray.position,d=ray.direction;
        double forward=-Vector3DotProduct(c.direction(),d);
        if(forward<=0) {clearPick();return;}
        Pick next;
        next.trace(*session,*active,{low,high},{o.x,o.y,o.z},{d.x,d.y,d.z},
                  rlGetCullDistanceNear()/forward,rlGetCullDistanceFar()/forward);
        if(next.part<0) {clearPick();return;}
        bool samePart=hit.part==next.part;
        bool sameGroup=samePart && hit.includes(*active,next.triangle);
        if(!samePart) whole=false;
        if(!sameGroup) {
            if(!whole) resetUV();
            textures.locate(*session,next.link);
        }
        candidates=-1;
        hit=next;
    }
    void highlight(const Controls& c,const Model& m) {
        if(hit.part<0 || c.wire) return;
        auto& r=m.ranges[hit.part];
        if(heat) prepare(m);
        Framing frame(low,high);
        BeginMode3D(c.camera());
        rlDisableBackfaceCulling();
        rlBegin(RL_TRIANGLES);
        for(size_t i=r.first;i<r.end;++i) if((heat && whole) || hit.includes(m,int(i))) {
            auto color=heat?faceTint(i):int(i)==hit.triangle?ORANGE:Color{207,123,57,255};
            rlColor4ub(color.r,color.g,color.b,255);
            for(auto j:m.mesh.triangles[i]) {
                auto p=frame.world(m.mesh.vertices[j].p);
                rlVertex3f(float(p[0]),float(p[1]),float(p[2]));
            }
        }
        rlEnd();
        if(heat) {
            rlBegin(RL_LINES);
            rlColor4ub(255,161,0,255);
            for(int k:{0,1,1,2,2,0}) {
                auto p=frame.world(m.mesh.vertices[m.mesh.triangles[hit.triangle][k]].p);
                rlVertex3f(float(p[0]),float(p[1]),float(p[2]));
            }
            rlEnd();
        }
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
        EndMode3D();
    }
    void uv(const Model& m,bool interactive) {
        const Range* r=hit.part<0?nullptr:&m.ranges[hit.part];
        const Link* l=whole || hit.link<0?nullptr:&session->links[textures.linkIndex(*session)];
        if(l && (l->reason || (l->slot && r->alternate.empty()))) {
            ui::text(noMapping,16,87,16,ORANGE);
            return;
        }
        bool alt=l && l->slot;
        auto coord=[&](unsigned j){return alt?r->alternate[j-r->firstCorner]:m.corners[j].st;};
        auto first=r?r->first:0,end=r?r->end:m.mesh.triangles.size();
        auto include=[&](size_t i) {
            return (!r || whole || hit.includes(m,int(i))) &&
                (alt || (m.corners[m.mesh.triangles[i][0]].flags&2));
        };
        float lo=0,hi=1;
        bool found=false;
        for(size_t i=first;i<end;++i) if(include(i)) {
            found=true;
            for(auto j:m.mesh.triangles[i]) for(float x:coord(j)) {lo=std::min(lo,x);hi=std::max(hi,x);}
        }
        auto point=[&](float u,float v) {
            double s=330./(double(hi)-lo);
            return Vector2{float(315+(double(u)-lo)*s),float(459-(double(v)-lo)*s)};
        };
        if(r && found) {
            auto triangle=[&](int i) {
                uvcheck::Tri t;
                for(int k=0;k<3;++k) {
                    auto p=coord(m.mesh.triangles[i][k]);
                    t[k]={p[0],p[1]};
                }
                return t;
            };
            if(report.flags.empty()) {
                report.run(int(first),int(end),include,triangle);
                prepare(m);
            }
            int next=-1;
            if(interactive && !playing && !pending && !dragging) {
                auto mouse=GetMousePosition();
                if(actions::canvasClick() &&
                   CheckCollisionPointRec(mouse,{315,129,330,330})) {
                    double scale=(double(hi)-lo)/330.;
                    uvcheck::Point p{lo+(mouse.x-315)*scale,lo+(459-mouse.y)*scale};
                    candidates=0;
                    for(size_t i=first;i<end;++i) if(include(i) && uvcheck::contains(triangle(int(i)),p)) {
                        ++candidates;
                        next=int(i);
                    }
                    if(candidates!=1) next=-1;
                } else if(IsKeyPressed(KEY_K) || IsKeyPressed(KEY_L)) {
                    candidates=-1;
                    next=IsKeyPressed(KEY_K)?distribution.least:distribution.most;
                } else if(IsKeyPressed(KEY_D)) {
                    candidates=-1;
                    for(size_t n=1;n<=end-first;++n) {
                        int i=int(first+(hit.triangle-first+n)%(end-first));
                        if(report.flags[i]) {next=i;break;}
                    }
                }
            }
            if(next>=0) {
                bool changed=!hit.includes(m,next);
                hit.triangle=next;
                if(changed) {
                    hit.bind(*session,m);
                    textures.locate(*session,hit.link);
                }
            }
            ui::text(TextFormat(quality,report.outside,report.flat,report.overlap,
                     report.incomplete?limited:""),16,108,15,report.incomplete?ORANGE:LIGHTGRAY,932);
            if(candidates>1) ui::text(TextFormat(multiple,candidates),16,150,16,ORANGE,284);
            else if(!candidates) ui::text(missUV,16,150,16,LIGHTGRAY);
            int flags=report.flags[hit.triangle];
            ui::text(TextFormat(triLabel,hit.triangle-int(first)),668,150,16,ORANGE);
            if(flags&1) ui::text(tile,668,177,16,LIGHTGRAY);
            if(flags&2) ui::text(flatUV,668,202,16,LIGHTGRAY);
            if(flags&4) ui::text(overUV,668,227,16,LIGHTGRAY);
            auto area=uvcheck::area(m,hit.triangle,triangle(hit.triangle));
            auto line=[](int y,const char* text,Color color=LIGHTGRAY) {
                ui::text(text,18,y,16,color,288);
            };
            line(204,relativeTitle,ui::accent);
            double relative=distribution.sum.ratio()?area.ratio()/distribution.sum.ratio():0;
            if(relative>0 && std::isfinite(relative)) line(231,TextFormat(relativeArea,relative));
            else line(231,badArea,ORANGE);
            line(257,TextFormat(exclusions,distribution.excluded));
            line(283,absolute?jumpDensity:jumpArea);
            if(!l) line(332,noDensity);
            else if(!m.meters) line(332,noScale);
            else if(l->image>=session->images.size() || !session->images[l->image].width)
                line(332,noResolution);
            else {
                auto& img=session->images[l->image];
                line(332,TextFormat(imageScale,img.width,img.height),ui::accent);
                double d=uvcheck::density(area,m.meters,*l,img);
                if(d) line(359,TextFormat(perMeter,d));
                else line(359,badDensity,ORANGE);
                line(386,preWrap);
            }

        }
        if(r && found && heat) {
            rlDrawRenderBatchActive();
            rlDisableBackfaceCulling();
            rlBegin(RL_TRIANGLES);
            for(size_t i=first;i<end;++i) if(include(i)) {
                auto color=faceTint(i);
                rlColor4ub(color.r,color.g,color.b,255);
                for(auto j:m.mesh.triangles[i]) {
                    auto st=coord(j);
                    auto q=point(st[0],st[1]);
                    rlVertex2f(q.x,q.y);
                }
            }
            rlEnd();
            rlDrawRenderBatchActive();
            rlEnableBackfaceCulling();
            legend();
        }
        auto a=point(0,1),b=point(1,0);
        DrawRectangleLinesEx({a.x,a.y,b.x-a.x,b.y-a.y},2,GRAY);
        rlBegin(RL_LINES);
        auto emit=[&](size_t i) {
            for(int k:{0,1,1,2,2,0}) {
                auto st=coord(m.mesh.triangles[i][k]);
                auto q=point(st[0],st[1]);
                rlVertex2f(q.x,q.y);
            }
        };
        rlColor4ub(112,217,238,255);
        for(size_t i=first;i<end;++i) if(include(i)) {
            if(heat && r && !ratios[i]) rlColor4ub(166,113,192,255);
            else rlColor4ub(112,217,238,255);
            emit(i);
        }
        if(r && include(hit.triangle)) {rlColor4ub(255,161,0,255);emit(hit.triangle);}
        rlEnd();
        ui::text(!found?zh::noUV:!r?uvLabel:whole?uvObject:uvScope,16,87,16,ui::accent);
    }
    void effects(const Controls& c) const {
        double span=std::max({high[0]-low[0],high[1]-low[1],high[2]-low[2]});
        auto world=[&](const static3d::Vec& v) {
            auto axis=[&](int k) {
                return span?float((v[k]-(low[k]+(high[k]-low[k])*.5))/span):0.f;
            };
            return Vector3{axis(0),axis(1),axis(2)};
        };
        BeginMode3D(c.camera());
        rlDisableBackfaceCulling();
        static3d::effects(c.camera(),*active,world,showPoints,showCurves,pointSize);
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
        EndMode3D();
        ui::text(TextFormat(fx,int(active->points.size()),showPoints?shown:hidden,pointSize,
                            int(active->strands.size()),showCurves?shown:hidden),16,80,16,ui::accent);
    }
    void draw(Controls c,bool available) {
        if(available) poll();
        auto& model=*active;
        if(available) select(c);
        if(textures.open) {
            resetUV();
            textures.draw(*session,model,c);
            if(hit.part>=0) {
                int i=textures.linkIndex(*session);
                if(i<hit.link || i>=hit.link+int(hit.rows)) hit={};
                else {
                    // Rows for a target are contiguous. Keep the first row as the base.
                    auto& range=model.ranges[hit.part];
                    if(session->links[i].mesh!=model.paths[range.path] ||
                       session->links[i].group!=range.group(hit.triangle)) hit={};
                }
            }
        }
        else if(model.empty()) ui::text(empty,370,277,19,LIGHTGRAY);
        else if(c.uv) uv(model,available);
        else {
            if(model.normalColors!=c.normals) {
                model.normalColors=c.normals;
                for(size_t i=0;i<model.corners.size();++i) {
                    auto& a=model.corners[i];
                    auto& color=model.mesh.vertices[i].color;
                    color=a.color;
                    if(model.normalColors) for(int k=0;k<3;++k)
                        color[k]=(a.flags&1)?uint8_t(127*(1+a.normal[k])):145;
                }
            }
            if(c.normals) c.vertex=true;
            // Preserve camera framing across time without losing the per-frame bounds.
            std::swap(low,model.mesh.low);
            std::swap(high,model.mesh.high);
            if(!model.mesh.triangles.empty()) static3d::drawGeometry(model.mesh,c,unused);
            std::swap(low,model.mesh.low);
            std::swap(high,model.mesh.high);
            highlight(c,model);
            if(!model.points.empty() || !model.strands.empty()) effects(c);
            if(heat && hit.part>=0 && !c.wire) legend();
            if(!model.mesh.triangles.empty() && c.normals && !(model.attributes&1)) ui::text(noNormal,16,103,16,ORANGE);
            else if(!model.mesh.triangles.empty() && !c.normals && c.vertex && !(model.attributes&4)) ui::text(noColor,16,103,16,ORANGE);
        }
        if(!textures.open && hit.part>=0 && !failure && !pending) {
            auto& r=model.ranges[hit.part];
            DrawRectangle(0,466,960,53,ui::panel);
            ui::text(TextFormat(picked,r.faces[hit.triangle-r.first],hit.faces,hit.triangles,hit.rows),
                     16,470,16,ORANGE,920);
            ui::text(hit.link<0?model.paths[r.path]:session->package[textures.row()],16,494,15,RAYWHITE,920);
        }
        if(!textures.open && c.inspect) {
            int step=IsKeyPressed(KEY_PAGE_DOWN)-IsKeyPressed(KEY_PAGE_UP);
            page=std::clamp(page+step,0,(int(model.paths.size())-1)/15);
            DrawRectangle(570,75,390,444,ui::panel);
            ui::text(tree,584,86,17,ui::accent);
            for(int j=0;j<15 && page*15+j<int(model.paths.size());++j)
                ui::text(model.paths[page*15+j],584,115+26*j,16,RAYWHITE,364);
        }
        DrawRectangle(0,0,960,75,ui::panel);
        DrawRectangle(0,519,960,81,ui::panel);
        ui::text(TextFormat(stats,model.meshes,model.instances,model.hidden,model.mesh.faces,
                            int(model.mesh.triangles.size())),16,10,19,ui::accent);
        std::string scale=model.meters?TextFormat(unit,model.meters):noUnit;
        ui::text(TextFormat(metrics,model.up==1?"Y":model.up==2?"Z":unknown,scale.c_str(),
                            model.cages,model.skipped),16,42,16,LIGHTGRAY);
        if(!session->package.empty()) ui::text(packageHint,745,10,16,ORANGE);
        timeline();
    }
};
// Only the UI thread constructs labels and commits a new document.
struct Loader {
    Queue queue;
    std::string path;
    std::optional<Result> completed;
    uint64_t ticket=0;
    void cancel() {
        queue.discard(true);
        ticket=0;
        completed.reset();
        path.clear();
    }
    bool start(const std::string& name,bool smoke) {
        if(smoke) {
            Result r;
            r.session=std::make_shared<Session>(name);
            r.time=r.session->begin;
            r.frame=r.session->sample(r.time);
            completed=std::move(r);
            return false;
        }
        path=name;
        ticket=queue.open(path);
        return true;
    }
    std::string poll() {
        if(ticket) {
            auto value=queue.take();
            if(value && value->id==ticket) {
                ticket=0;
                completed=std::move(value);
                return std::move(path);
            }
        }
        return {};
    }
    std::unique_ptr<View> finish() {
        Result r=std::move(completed.value());
        completed.reset();
        if(r.error) std::rethrow_exception(r.error);
        return std::make_unique<View>(queue,std::move(r));
    }
};
#endif
}
