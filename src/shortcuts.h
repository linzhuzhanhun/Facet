#pragma once
// Passive, hold-to-read overlay. The active view retains all input ownership.
namespace shortcuts {
inline constexpr Rectangle startTour{682,109,168,40};
inline const char *tourLabel=zh::add(actions::guide.label);
inline const char *pin=zh::add("当前操作    ·    H / Esc / 单击返回"),
    *navigation=zh::add("Ctrl+O 打开    F10 菜单    F6 切换布局    F7 人比循环（场景 / 关 / 模型旁）    中键环绕    Shift + 中键平移    滚轮缩放    左右调灯"),
    *special=zh::add("Ctrl+O 打开    F10 菜单    F6 切换布局    H 快捷键    F2 使用引导"),
    *heading=zh::add("当前操作    ·    松开 F1 返回"),
    *model=zh::add("F 聚焦    I 检查    T 贴图    U 首套 UV    Z 线框    W 白模    B 双面"),
    *blocked=zh::add("退出贴图或 UV 检查后可用 G / R / S    N 变换栏    Shift+N 法线"),
    *noSave=zh::add("此版本未启用 FBX 另存，项目仅保存预览"),
    *saveRule=zh::add("确认变换后可尝试 Ctrl+E 另存受限静态单网格"),
    *rasterKeys=zh::add("F 适配    空格 原大    滚轮缩放    中键平移    P 平铺    B 边界"),
    *alpha=zh::add("4 查看透明通道"),*noAlpha=zh::add("无源透明通道，无法查看 Alpha"),
    *channel=zh::add("0 彩色或灰度    1–3 可用颜色通道"),
    *mip=zh::add("[ ] 切换 mip"),*layers=zh::add("PgUp / PgDn 数组层"),
    *faces=zh::add("左右键 立方体面"),*ev=zh::add("[ ] 曝光    T 映射"),
    *bcEv=zh::add("- / = 曝光    T 映射"),
    *pathKeys=zh::add("只读刀路    E 挤出    T 空移    I 跳过记录"),
    *noIssues=zh::add("没有跳过记录可定位"),
    *cadKeys=zh::add("左键选择    A 全显    M 测距    V 颜色    Z 线框"),
    *isolate=zh::add("S 隔离选中零件"),*noPart=zh::add("先选中零件再按 S 隔离");
struct Card {
    int y=167,spacing=35;
    Card(bool pinned,bool modelView) {
        DrawRectangle(83,96,794,407,{25,30,37,254});
        DrawRectangleLines(83,96,794,407,ui::accent);
        ui::text(pinned?pin:heading,110,118,20,ui::accent);
        if(pinned){
            bool hover=CheckCollisionPointRec(GetMousePosition(),startTour);
            DrawRectangleRounded(startTour,.42f,8,hover?RAYWHITE:ui::accent);
            ui::text(tourLabel,714,119,16,BLACK);
        }
        ui::text(modelView?navigation:special,110,475,15,LIGHTGRAY,738);
    }
    void line(const char* text,Color color=RAYWHITE) {
        ui::text(text,110,y,17,color,738);
        y+=spacing;
    }
    void fbx(const placement::Editor& e,const Controls& c) {
        if(e.op!=placement::Idle) {
            line(e.absolute?placement::note:placement::axisHint);
            line(placement::confirm);
            line(placement::status,ORANGE);
            return;
        }
        line(model);
        line(e.canBegin(c)?placement::tips:blocked);
        line(placement::project::hint);
#ifdef FACET_STATIC_FBX_SAVE
        line(saveRule);
#else
        line(noSave,ORANGE);
#endif
        if(e.canThumbnail()) {line(thumb::guide);line(thumb::shift);}
        else line(placement::status,ORANGE);
    }
    void image(const raster::View& v) {
        line(rasterKeys);
        if(v.enabled(1)) line(channel);
        if(!v.pic.alpha) line(noAlpha,ORANGE);
        else if(v.enabled(4)) line(alpha);
        line(raster::histToggle);
        if(v.histogram.open) line(raster::regionHelp);
        if(v.pic.data) line(mip);
        if(v.pic.layers>1) line(layers);
        if(v.pic.faces>1) line(faces);
        if(!v.pic.linear.empty()) line(v.pic.data?bcEv:ev);
    }
    void assembly(const cad::View& v) {
        line(cadKeys);line(v.selected>=0?isolate:noPart);
        line(cad::cutHelp);line(cad::focusHint);line(cad::meta);line(cad::pages);
    }
    void path(const gcode::Path& p,const gcode::Preview& v) {
        line(pathKeys);line(gcode::hint);
        if(p.issues.empty()) line(noIssues);
        else if(v.details) line(gcode::locate);
    }
};
}
