#include <cstdio>
#include "preferences.h"
#ifdef _WIN32
void launchThumbnailSettings(void*);
void* associateViewportIme(void*,void*);
#endif
#include "file_picker.h"
#include "static_surface.h"
#include "welcome.h"
#include "format_menu.h"
#include "ui.h"
#include "view.h"
#include "reference.h"
#include "dimensions.h"
#include "gcode/view.h"
#include "static3d/view.h"
#include "web3d/view.h"
#include "svg/view.h"
#include "raster/view.h"
#include "dxf/view.h"
#include "cad/view.h"
#include "abc/view.h"
#include "usd/view.h"
#include "format_routes.h"
#include "thumbnail/batch.h"
#include "transform/project_ui.h"
#ifdef FACET_STATIC_FBX_SAVE
#include "fbxsave/entry.h"
#endif
#include "obj/view.h"
#include "gltf/view.h"
#include "shortcuts.h"
#include "motion/player.h"
#include "fbxmaps/panel.h"
#include <iostream>
#include <cstdlib>
#include <memory>
#include <filesystem>

namespace {
enum class Reader { Unknown, Project, Fbx, Obj, Gltf, Usd, Abc, Cad, Dxf, Image, Svg, Web, Static, Gcode };
Reader readerFor(const std::string& ext) {
    if (ext==".facet") return Reader::Project;
    if (ext==".gltf" || ext==".glb") return Reader::Gltf;
    if (ext==".obj" || ext==".dae" || ext==".3ds") return Reader::Obj;
    if (ext==".fbx") return Reader::Fbx;
    if (usd::accepts(ext)) return Reader::Usd;
    if (ext==".abc") return Reader::Abc;
    if (cad::accepts(ext)) return Reader::Cad;
    if (plots::accepts(ext) || ext==".dxf" || ext==".kicad_pcb") return Reader::Dxf;
    if (raster::accepts(ext)) return Reader::Image;
    if (ext==".svg") return Reader::Svg;
    if (web3d::accepts(ext)) return Reader::Web;
    if (static3d::accepts(ext)) return Reader::Static;
    if (ext==".gcode" || ext==".gco") return Reader::Gcode;
    return Reader::Unknown;
}
}

struct Document {
    StaticSurface staticSurface;
    std::string source;
    thumb::Panel thumbnail;
    placement::project::Session project;
    Scene scene;
    View view;
    cornerlines::Overlay lines;
    placement::Editor editor;
    motion::Player player;
    joints::Overlay bones;
    fbxmaps::Panel materials;
    maps::Bank bank;
    ui::Labels labels;
    explicit Document(const char* path):source(path),project(source),scene(loadFbx(path)),view(scene),editor(scene),player(scene),bank(scene,path),labels(scene) {if(!player.rig.incomplete)scene.bones=player.rig.list.size();}
};
inline const char* groundHelp=zh::add("F3 地面网格    Shift+F3 间距（初始跨度的 1/10、1/5、1/20）    F5 统计与尺寸");
#ifdef _WIN32
int wmain(int argc,wchar_t** args) {
    std::vector<std::string> paths;
    for (int i=0;i<argc;++i) paths.push_back(std::filesystem::path(args[i]).u8string());
    // Keep the UTF-8 strings alive through both CLI and GUI dispatch.
    std::vector<char*> pointers;
    for (auto& path:paths) pointers.push_back(path.data());
    pointers.push_back(nullptr);
    char** argv=pointers.data();
#else
int main(int argc,char** argv) {
#endif
    bool smoke=argc>2 && std::string(argv[2])=="--smoke";
    bool batch=argc>1 && std::string(argv[1])=="--thumbnails";
    bool thumbnail=argc>2 && std::string(argv[2])=="--thumbnail";
    SetConfigFlags((batch || thumbnail)?FLAG_WINDOW_HIDDEN:FLAG_MSAA_4X_HINT);
    InitWindow(960,600,zh::title);
    if (!IsWindowReady()) {
#ifdef __linux__
        std::fputs("Facet: 图形窗口初始化失败，请检查 DISPLAY、显示服务和 OpenGL 驱动。\n", stderr);
#else
        std::fputs("Facet: 图形窗口初始化失败，请检查显示服务和 OpenGL 驱动。\n", stderr);
#endif
        return 2;
    }
    if (batch || thumbnail) {
        int result=batch?thumb::batch(argc,argv):thumb::command(argc,argv);
        CloseWindow();
        return result;
    }
    SetTargetFPS(60);
    prefs::Store settings(!smoke);
    shell::Layout layout;
    shell::Menu menu;
    actions::Binding pending{};
    layout.style=settings.current.codex?shell::Style::Codex:shell::Style::Minimal;
    shell::Welcome tour;
    std::unique_ptr<ui::Labels> tourHeading;
    bool warned=false;
    double warningUntil=0;
    auto persist=[&]{
        settings.current.codex=layout.codex();
        settings.flush();
    };
    auto finishTour=[&]{
        tour.close();
        tourHeading.reset();
        settings.current.seen=true;
        persist();
    };
    std::unique_ptr<ui::Labels> fallback;
    std::unique_ptr<Document> doc;
    std::unique_ptr<obj::Document> object;
    std::unique_ptr<gltf::Document> asset;
    std::unique_ptr<gcode::Path> toolpath;
    gcode::Preview preview;
    std::unique_ptr<static3d::Data> geometry;
    static3d::Cloud cloud;
    std::unique_ptr<web3d::View> web;
    std::unique_ptr<raster::View> picture;
    std::unique_ptr<svg::View> vectorArt;
    std::unique_ptr<dxf::View> drawing;
    std::unique_ptr<cad::View> solid;
    std::unique_ptr<abc::View> cache;
    usd::Loader loader;
    std::unique_ptr<usd::View> stage;
    Controls controls;
    ruler::Tool measure;
    placement::Pose measuredPose;
    std::string error;
    std::filesystem::path lastFolder;
    auto open=[&](const std::string& path,bool completed=false){
        if(!completed) {
            loader.cancel();
            if(stage) stage->pauseRequests();
        }
        Reader reader=Reader::Unknown;
        std::string ext;
        try {
            ext=std::filesystem::u8path(path).extension().u8string();
            for (auto& ch:ext) ch=char(std::tolower((unsigned char)ch));
            reader=readerFor(ext);
            if(reader==Reader::Project) {
                if(!doc) {error=placement::project::need;return false;}
                if(doc->player.active) {error=motion::locked;return false;}
                error.clear();
                doc->project.run(doc->editor,doc->scene,doc->view,controls,false,std::filesystem::u8path(path));
                return true;
            }
            if (reader==Reader::Usd) {
                if(!completed && loader.start(path,smoke)) {
                    error.clear();
                    return true;
                }
                stage=loader.finish();
            } else if (reader==Reader::Abc) {
                cache=std::make_unique<abc::View>(path);
            } else if (reader==Reader::Cad) {
                solid=std::make_unique<cad::View>(path);
            } else if (reader==Reader::Dxf) {
                drawing=std::make_unique<dxf::View>(path,ext);
            } else if (reader==Reader::Image) {
                picture=std::make_unique<raster::View>(path,ext);
            } else if (reader==Reader::Svg) {
                vectorArt=std::make_unique<svg::View>(path);
            } else if (reader==Reader::Web) {
                web=std::make_unique<web3d::View>(path,ext==".x3d");
            } else if (reader==Reader::Gltf) {
                asset=std::make_unique<gltf::Document>(path);
            } else if (reader==Reader::Obj) {
                object=std::make_unique<obj::Document>(path,ext);
            } else if (reader==Reader::Static) {
                geometry=std::make_unique<static3d::Data>(static3d::load(path,ext));
            } else if (reader==Reader::Gcode) {
                toolpath=std::make_unique<gcode::Path>(gcode::load(path));
                preview.reset(*toolpath);
            } else {
                if (reader!=Reader::Fbx) throw std::runtime_error("Expected .fbx");
                doc=std::make_unique<Document>(path.c_str());
            }
            // Release inactive views only after construction succeeds. Pending USD
            // loads and project edits return earlier and retain the current document.
            if (reader!=Reader::Gltf) asset.reset();
            if (reader!=Reader::Obj) object.reset();
            if (reader!=Reader::Fbx) doc.reset();
            if (reader!=Reader::Gcode) {
                preview.release();
                toolpath.reset();
            }
            if (reader!=Reader::Usd) stage.reset();
            if (reader!=Reader::Abc) cache.reset();
            if (reader!=Reader::Cad) solid.reset();
            if (reader!=Reader::Dxf) drawing.reset();
            if (reader!=Reader::Image) picture.reset();
            if (reader!=Reader::Svg) vectorArt.reset();
            if (reader!=Reader::Web) web.reset();
            if (reader!=Reader::Static) geometry.reset();
            if (geometry && geometry->triangles.empty()) cloud.reset(geometry->vertices.size());
            else cloud.release();
            controls=Controls{};
            controls.human=settings.current.human;
            if(doc||asset||object){
                const auto& s=doc?doc->scene:asset?asset->model.scene:object->model.scene;
                controls.calibrated=s.metersPerUnit.has_value();
            }
            measure={};measuredPose={};
            if (stage || web) controls.vertex=true;
            if (geometry) controls.vertex=geometry->colored;
            if (doc) for (size_t i=0;i<doc->bank.items.size();++i) {
                if (doc->bank.items[i].texture.id) {controls.selected=int(i); break;}
            }
            error.clear();
            std::error_code pathError;
            auto absolute=std::filesystem::absolute(std::filesystem::u8path(path),pathError);
            if(!pathError)lastFolder=absolute.parent_path();
            auto title=std::string("Facet | ")+std::filesystem::u8path(path).filename().u8string()+"   [H / F1]";
            SetWindowTitle(title.c_str());
            return true;
        } catch(const std::exception& e) {
            error=e.what();

            if (reader==Reader::Usd) error=usd::message(e);
            else if (reader==Reader::Abc) error=abc::message(e);
            else if (reader==Reader::Cad) {
                auto detail=dynamic_cast<const cad::Error*>(&e);
                error=cad::errors[int(detail?detail->reason:cad::Problem::Read)];
            } else if (reader==Reader::Dxf) {
                auto detail=dynamic_cast<const dxf::Failure*>(&e);
                error=plots::accepts(ext)?dxf::plotError(detail):ext==".kicad_pcb"?dxf::pcbFail:detail?dxf::message(*detail):dxf::fail;
            } else if (reader==Reader::Svg) error=svg::message(e);
            else if (reader==Reader::Image) error=raster::message(e);
            else if (reader==Reader::Gltf) error=gltf::message(e);
            else if (reader==Reader::Obj) error=obj::message(e);
            else if (reader==Reader::Web) error=web3d::message(e);
            else if (reader==Reader::Static) {
                auto detail=dynamic_cast<const static3d::Error*>(&e);
                error=detail?static3d::message(*detail):static3d::failure;
            } else if (reader==Reader::Gcode) error=gcode::fail;
            else error=error=="Expected .fbx"?zh::wrong:zh::bad;
            std::error_code ec;
            if (!std::filesystem::exists(std::filesystem::u8path(path),ec)) error=zh::missing;
            if (doc || asset || object || toolpath || picture || vectorArt || web || geometry || drawing || solid || cache || stage) error+=zh::keep;
            std::cerr<<error<<'\n';
            return false;
        }
    };
    auto demo=std::filesystem::path("samples/tiles.fbx");
    std::error_code sampleError;
    if (argc==1 && !std::filesystem::exists(demo,sampleError)) {
#ifdef _WIN32
        // raylib 5.5 returns a system-code-page path here, not necessarily UTF-8.
        wchar_t* program=nullptr;
        if (_get_wpgmptr(&program)!=0 || !program || !*program) program=args[0];
        demo=std::filesystem::path(program).parent_path()/demo;
#else
        demo=std::filesystem::u8path(GetApplicationDirectory())/demo;
#endif
    }
    if ((argc>1||std::filesystem::is_regular_file(demo,sampleError)) &&
        !open(argc>1?std::string(argv[1]):demo.u8string()) && smoke) {
        CloseWindow();
        return 1;
    }
    if(doc && argc==4 && std::string(argv[2])=="--project")
        doc->project.run(doc->editor,doc->scene,doc->view,controls,false,std::filesystem::u8path(argv[3]));
    if(argc==1&&!settings.current.seen)tour.show();
    // The viewport accepts commands and ASCII TRS numbers only.
#ifdef _WIN32
    void* originalIme=associateViewportIme(GetWindowHandle(),nullptr);
#endif
    auto restoreIme=[&]{
#ifdef _WIN32
        if(originalIme)associateViewportIme(GetWindowHandle(),originalIme);
#endif
    };
    int frames=0;
    while (!WindowShouldClose()) {
        auto path=droppedFile();
        if(!path.empty()){menu.close();pending={};}
        actions::selected=pending;
        pending={};
        if(menu.opened()){pending=menu.frame();continue;}
        bool modal=doc&&doc->editor.op!=placement::Idle;
#ifdef _WIN32
        if(path.empty()&&!modal&&!layout.help&&!tour.open()&&actions::requested(actions::shellSettings)){
            launchThumbnailSettings(GetWindowHandle());
            actions::selected={};
            continue;
        }
#endif
        if(path.empty()&&!modal&&!layout.help&&!IsKeyDown(KEY_F1)&&
           (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)||actions::requested(actions::openFile))&&
           !IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)&&!IsMouseButtonDown(MOUSE_BUTTON_RIGHT)&&
           actions::pressed(actions::openFile)){
            bool quit=false;
            SetExitKey(KEY_NULL);
            try{
                std::error_code ec;
                auto folder=std::filesystem::is_directory(lastFolder,ec)?lastFolder:std::filesystem::current_path();
                path=picker::pick(folder,doc&&!doc->player.active,quit);
            }catch(const std::exception&){error=picker::failed;}
            actions::selected={};
            // Consume dialog-close input before it can reach transforms or playback.
            PollInputEvents();
            if(!tour.open())SetExitKey(KEY_ESCAPE);
            if(quit)break;
            if(path.empty())continue;
        }
        if(!path.empty()&&tour.open())finishTour();
        if(!path.empty()&&layout.help)layout.toggleHelp();
        if (!path.empty()) open(path);
        else if (auto ready=loader.poll();!ready.empty()) open(ready,true);
        if (!doc && !asset && !object && !drawing && !solid && !cache && !stage && !fallback) fallback=std::make_unique<ui::Labels>(Scene{});
        ui::current=asset?asset->labels.font:object?object->labels.font:stage?stage->font():cache?cache->font():solid?solid->labels.font:drawing?drawing->labels.font:doc?doc->labels.font:fallback->font;
        if (!ui::current.texture.id) {
            std::cerr<<zh::fontError<<'\n';
            picture.reset();
            vectorArt.reset();
            asset.reset();
            object.reset();
            doc.reset();
            fallback.reset();
            restoreIme();
            CloseWindow();
            return 2;
        }
        modal=doc&&doc->editor.op!=placement::Idle;
        bool busy=modal||IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)||IsMouseButtonDown(MOUSE_BUTTON_RIGHT)||
                  IsMouseButtonDown(MOUSE_BUTTON_LEFT);
        bool startFromHelp=layout.help&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&
                           CheckCollisionPointRec(GetMousePosition(),shortcuts::startTour);
        if(!tour.open()&&(startFromHelp||(!busy&&actions::pressed(actions::guide)))){
            if(layout.help)layout.toggleHelp();
            tour.show();
        }
        if(tour.open()){
            if(!tourHeading){
                auto titles=std::string(shell::tour::hero)+shell::tour::navigation+shell::tour::inspect;
                tourHeading=std::make_unique<ui::Labels>(Scene{},46,titles.c_str());
            }
            BeginDrawing();
            bool finished=tour.draw(tourHeading->font);
            EndDrawing();
            if(tour.browse)pending=actions::openFile;
            else if(finished)finishTour();
            continue;
        }
        bool moving=doc&&doc->player.active;
        bool measurable=doc||asset||object||(geometry&&!geometry->triangles.empty());
        auto showHelp=[&](bool pinned){
            shortcuts::Card card(pinned,doc||asset||object);
            if((measurable||web)&&!modal)card.line(groundHelp);
            if((doc||asset||object)&&!modal)card.line(dimensions::help);
            if(measurable){card.spacing=25;card.line(ruler::help);}
            if(doc||asset||(object&&object->format==obj::Document::Obj))card.line(cornerlines::help);
            if(doc) {
                if(!doc->scene.textures.empty())card.line(fbxmaps::help);
                if(!doc->player.rig.list.empty())card.line(joints::help);

                if(!moving) card.fbx(doc->editor,controls);
                if(doc->scene.clips && doc->editor.canThumbnail()) {
                    auto support=doc->player.support;
                    card.line(support==motion::Issue::None?motion::help:motion::errors[int(support)]);
                    if(moving) card.line(motion::locked,ORANGE);
                }
            }
            else if(picture) card.image(*picture);
            else if(solid) card.assembly(*solid);
            else if(toolpath) card.path(*toolpath,preview);
#ifdef FACET_OPENUSD
            else if(stage) card.line(usd::guide);
#endif
#ifdef FACET_ALEMBIC
            else if(cache) card.line(abc::help);
#endif
            else if(drawing) card.line(dxf::help);
            else if(vectorArt) card.line(svg::help);
            else if(asset) {card.line(gltf::guide);if(asset->model.scene.bones)card.line(joints::help);if(asset->model.scene.clips)card.line(motion::help);card.line(zh::guide);}
            else if(object) {card.line(object->keys());card.line(zh::guide);}
            else if(web) {card.line(web3d::guide);card.line(web3d::keys);}
            else if(geometry) card.line(geometry->triangles.empty()?
                TextFormat(static3d::cloudHelp,cloud.pointSize()):static3d::isPrint(*geometry)?static3d::printHelp:static3d::help);
            else card.line(zh::drop);
        };
        bool special=drawing||solid||geometry||toolpath||picture||stage||cache||web||vectorArt;
        bool print=geometry&&static3d::isPrint(*geometry);
        if(layout.poll(modal,doc||asset||object||special)){
            BeginDrawing();
            ClearBackground(ui::background);
            showHelp(true);
            EndDrawing();
            continue;
        }
        actions::quickVisible=special&&layout.codex();
        auto& pref=settings.current;
        if((measurable||web)&&!busy){
            if(actions::pressed(actions::grid)){pref.grid=!pref.grid;persist();}
            if(pref.grid&&actions::pressed(actions::spacing)){pref.spacing=(pref.spacing+1)%3;persist();}
        }
        if((measurable||web)&&!busy&&actions::pressed(actions::stats)){
            settings.current.stats()=!settings.current.stats();
            persist();
        }
        if((doc||asset||object)&&!busy&&actions::pressed(actions::extents))controls.extents=!controls.extents;
        if((doc||asset||object)&&!busy){
            for(int i=0;i<lengths::count;i++){
                if(actions::requested(actions::unitChoice(i,false))){pref.units.display=i;persist();}
                if(!controls.calibrated&&actions::requested(actions::unitChoice(i,true))){pref.units.assumed=i;persist();}
            }
        }
        controls.units=pref.units;
        controls.grid=(measurable||web)&&pref.grid;
        controls.spacing=pref.spacing;
        controls.statistics=layout.codex()?pref.statsA:pref.statsB;
        if(doc&&!modal)doc->player.poll(doc->scene,doc->view,doc->editor);
        moving=doc&&doc->player.active;
        if(doc && IsKeyPressed(KEY_HOME) && error==motion::locked) error.clear();
        bool projectAction=doc && !modal && !moving && doc->project.poll(doc->editor,doc->scene,doc->view,controls);
#ifdef FACET_STATIC_FBX_SAVE
        if(doc && !modal && !moving && !projectAction) projectAction=placement::fbxsave::poll(doc->project,doc->editor);
#endif
        if(projectAction) error.clear();
        bool consumed=doc && !moving && (projectAction ||
                              doc->editor.poll(doc->scene,doc->view,controls));
        if (drawing) drawing->poll();
        else if (!vectorArt && !picture && !consumed) controls.poll(bool(doc),bool(doc||asset||object||web||print),bool(toolpath));
        if(doc && !consumed && (moving || doc->editor.changed()) &&
           (actions::pressed(actions::binding(Command::Focus,true)) || IsKeyPressed(KEY_KP_DECIMAL))) doc->editor.focus(controls,doc->view);
        if(doc && !moving && !consumed && doc->editor.canThumbnail()) doc->thumbnail.poll(doc->scene,doc->view,doc->source,doc->bank);

        if(measurable&&!consumed&&actions::pressed(actions::measure)){
            measure.on=!measure.on;
            measure.reset();
        }
        BeginDrawing();
        Color bg=doc||asset||object||(special&&!layout.codex()&&!toolpath&&!(geometry&&geometry->triangles.empty()))?layout.background():ui::background;
        ClearBackground(bg);
        if(controls.grid){
            float floor=0;
            if(web)floor=float((web->m.mesh.low[1]-web->state.center[1])/web->state.span);
            else if(geometry)floor=static3d::Frame(*geometry)(geometry->low).y;
            else floor=humanref::origin(doc?doc->editor.original:asset?asset->base:object->view.bounds).y;
            if(!(web&&controls.uv))ground::draw(controls.camera(),floor,controls.spacing,bg);
        }
        if (stage) stage->draw(controls,!loader.ticket);
        else if (cache) cache->draw(controls);
        else if (solid) {solid->poll(controls); solid->draw(controls);}
        else if (drawing) drawing->draw();
        else if (picture) picture->draw();
        else if (vectorArt) vectorArt->draw();
        else if (asset) asset->draw(controls,measure.on);
        else if (object) object->draw(controls,measure.on);
        else if (web) {
            web->draw(controls,cloud);
            const auto& frame=web->state;
            humanref::draw({-.25f,float((web->m.mesh.low[1]-frame.center[1])/frame.span),0},
                           1.8/(web->m.meters*frame.span),controls,
                           (web->m.mesh.high[0]-web->m.mesh.low[0])/(2*frame.span),
                           (web->m.mesh.high[2]-web->m.mesh.low[2])/(2*frame.span));
        }
        else if (geometry) {
            static3d::draw(*geometry,controls,cloud,measure.on?&measure:nullptr);
            if(print){
                static3d::Frame frame(*geometry);
                humanref::draw({-.25f,float((geometry->low[2]-frame.center[2])/frame.span),0},
                               1800./frame.span,controls,
                               (geometry->high[0]-geometry->low[0])/(2*frame.span),
                               (geometry->high[1]-geometry->low[1])/(2*frame.span));
            }
        }
        else if (toolpath) {
            preview.poll(*toolpath);
            preview.draw(*toolpath,controls);
        } else if (doc) {
            auto& edit=doc->editor;
            bool locked=moving || !edit.canThumbnail();
            doc->materials.poll(doc->scene,controls,doc->bank,!consumed && !doc->bones.only());
            Controls shown=controls;

            if(!consumed)doc->bones.poll(doc->player.rig);
            BeginMode3D(shown.camera());
            if(!doc->bones.only()){
                if(moving||edit.op!=placement::Idle||doc->materials.role!=fbxmaps::Material||
                   !doc->staticSurface.draw(doc->scene,shown,doc->bank,doc->view,edit.shown))
                    doc->materials.draw(doc->scene,shown,doc->bank,doc->view);
                auto& lines=doc->lines;
                if(!consumed)lines.poll();
                if(lines.on&&!moving&&lines.rest.empty())cornerlines::collect(doc->scene,nullptr,lines.rest);
                lines.draw(doc->view,moving?doc->player.sourceNormals:lines.rest,true,edit.shown);
            }
            EndMode3D();
            Vector2 locator{-100,-100};
            if(!doc->bones.only()){
                dimensions::draw(doc->scene,doc->view.bounds,edit.original,shown,false);
                humanref::draw(doc->scene,edit.original,shown,&locator);
            }
            doc->bones.draw(doc->player.rig,moving?&doc->player.origins:nullptr,edit.original,shown,doc->scene.metersPerUnit,edit.shown);
            if(!doc->bones.only() && !shown.maps)doc->materials.note();
            ui::overlay(doc->scene,doc->view.bounds,shown,doc->bank,layout.codex()?settings.current.statsA:settings.current.statsB,layout.codex());
            bool rail=!consumed&&!measure.on&&!edit.panel&&!shown.maps&&!shown.inspect&&!shown.uv&&
                      doc->materials.role==fbxmaps::Material&&!doc->bones.only()&&error.empty();
            layout.draw(shown,true,consumed,doc->bones.only(),rail);
            layout.dock(shown,consumed,rail);
            // Only the locator ring crosses the floating toolbar, never an enlarged person.
            if(layout.codex()&&locator.y>=496&&locator.x<=490)humanref::ring(locator);
            if(!doc->bones.only()&&!shown.maps&&!shown.uv&&!shown.inspect)doc->lines.note();
            if(!consumed) {
                controls=shown;
            }
            if(!locked) doc->thumbnail.draw(layout.codex());
            if(!moving) placement::overlay(edit,doc->scene,doc->view,controls,layout.codex());
            if(!moving) doc->project.draw(edit);
            doc->player.draw(doc->scene,edit);
#ifdef FACET_STATIC_FBX_SAVE
            placement::fbxsave::draw(edit);
#endif
        } else {
            ui::text(zh::drop,360,270,24,ui::accent);
            Rectangle button{370,323,220,42};
            bool hit=CheckCollisionPointRec(GetMousePosition(),button);
            DrawRectangleRounded(button,.4f,8,hit?ui::accent:ui::panel);
            ui::text(picker::title,399,333,18,hit?BLACK:RAYWHITE);
            if(hit&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT))pending=actions::openFile;
        }
        if(asset||object)
            layout.draw(controls,false,false,false);
        if(measure.on && (doc||asset||object)){
            if(doc||asset){
                const auto& player=doc?doc->player:asset->player;
                measure.frame(player.active,player.clip,player.time);
            }
            if(doc){
                if(!(measuredPose==doc->editor.shown)){
                    measure.reset();measuredPose=doc->editor.shown;
                }
                measure.mesh(controls,doc->scene,doc->view,
                    consumed||doc->editor.panel||doc->player.playing||doc->bones.only(),
                    nullptr,doc->materials.role!=fbxmaps::Material,true);
            }else if(asset){
                measure.mesh(controls,asset->model.scene,asset->view,asset->player.playing||asset->bones.only(),
                             &asset->both,asset->mode!=gltf::Base);
            }else measure.mesh(controls,object->model.scene,object->view,false,nullptr,object->normal);
        }
        if (loader.ticket) ui::text(usd::loading,20,156,18,ui::accent);
        if (!error.empty()) { DrawRectangle(0,152,960,28,ui::panel); ui::text(error,20,156,18,ORANGE); }
        if(settings.current.codex!=layout.codex()||((doc||asset||object||web||print)&&settings.current.human!=controls.human)){
            if(doc||asset||object||web||print)settings.current.human=controls.human;
            persist();
        }
        if(!smoke&&settings.blocked&&!warned){warned=true;warningUntil=GetTime()+5;}
        if(GetTime()<warningUntil){
            DrawRectangle(216,557,528,35,ui::panel);
            ui::text(shell::tour::fallback,244,565,16,ORANGE);
        }
        if((doc||asset||object)&&!consumed&&!modal&&!layout.help&&!IsKeyDown(KEY_F1)&&!loader.ticket){
            const auto& scene=doc?doc->scene:asset?asset->model.scene:object->model.scene;
            const auto& view=doc?doc->view:asset?asset->view:object->view;
            const auto& lines=doc?doc->lines:asset?asset->lines:object->lines;
            bool surface=doc?!doc->bones.only():!asset||!asset->bones.only();
            bool pane=doc&&doc->editor.panel;
            bool canThumb=doc&&!moving&&doc->editor.canThumbnail();
            bool playing=doc?doc->player.playing:asset&&asset->player.playing;
            bool allow=surface&&!measure.on&&!pane&&!controls.maps&&!controls.inspect&&!controls.uv&&
                       !playing&&error.empty()&&!controls.vertex;
            if(doc)allow=allow&&doc->materials.role==fbxmaps::Material&&!doc->bones.mode;
            if(asset)allow=allow&&!asset->bones.mode;
            menu.begin(layout,controls,view,doc?doc->editor.original:asset?asset->base:view.bounds,allow,!doc,[&](bool opening){
                menu.build(controls,bool(doc),doc&&!moving,doc&&!doc->editor.history.undo.empty(),
                       pane||playing,canThumb,controls.calibrated,
                       settings.current.stats(),measure.on,lines.on,!scene.uvFaces.empty(),
                       scene.colorSets,!scene.textures.empty(),!object||object->format==obj::Document::Obj,surface,
                       opening&&doc&&!moving&&doc->project.available());
            });
        }
        if(special&&!layout.help&&!IsKeyDown(KEY_F1)&&!loader.ticket){
            shell::FormatViews views{drawing.get(),picture.get(),vectorArt.get(),toolpath.get(),preview,
                                     geometry.get(),web.get(),solid.get(),cache.get(),stage.get()};
            views.draw(menu,layout,controls,bg,measure.on,error.empty(),pending);
        }
        if(IsKeyDown(KEY_F1))showHelp(false);
        EndDrawing();
        if (smoke && ++frames==3) {
            TakeScreenshot("smoke.png");
            controls.execute(Command::White);
            controls.execute(Command::Wire);
            controls.execute(Command::Both);
            controls.execute(Command::Inspect);
        }
        if (smoke && frames==5) {
            TakeScreenshot("inspect.png");
            controls.execute(Command::Maps);
            controls.execute(Command::White);
            controls.execute(Command::Wire);
            controls.execute(Command::Normals);
        }
        if (smoke && frames==7) {
            TakeScreenshot("maps.png");
            controls.execute(Command::Channel,{4,0});
        }
        if (smoke && frames==9) {
            TakeScreenshot("alpha.png");
            controls.execute(Command::Maps);
            controls.execute(Command::Vertex);
        }
        if (smoke && frames==11) {
            TakeScreenshot("colors.png");
            break;
        }
    }
    menu.close();
    loader.cancel();
    stage.reset();
    cache.reset();
    solid.reset();
    drawing.reset();
    picture.reset();
    vectorArt.reset();
    cloud.release();
    preview.release();
    asset.reset();
    object.reset();
    doc.reset();
    tourHeading.reset();
    fallback.reset();
    restoreIme();
    CloseWindow();
    return smoke && frames!=11 ? 3 : 0;
}
