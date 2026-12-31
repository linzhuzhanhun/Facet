# Facet · 中文模型与贴图检查器

适合快速核对模型尺寸、材质、骨架与贴图，也能只读查看打印刀路和电路图。功能取决于构建选项。自主代码采用 MIT，第三方依赖及样例许可见 [THIRD_PARTY.md](THIRD_PARTY.md)。

## 下载 v1.0.0

[Windows x64 便携包](https://github.com/linzhuzhanhun/Facet/releases/download/v1.0.0/Facet-v1.0.0-Win64-portable.zip) · [SHA256](https://github.com/linzhuzhanhun/Facet/releases/download/v1.0.0/SHA256SUMS.txt)

完整解压后运行 Facet.exe。无需安装，启动不会接管系统缩略图。便携包未签名，包内保留验收阶段标识。可选重型后端需另行构建。

## 第一次打开

如果已有可信便携构建，保留同目录依赖和 samples，直接运行 Facet.exe 或 Facet，无需启用系统缩略图。拖入单文件，或用 Ctrl+O 选择 samples/tiles.fbx。house.fbx 故意缺少 missing.png，适合检查缺图提示。中文依赖系统字体。

- H 打开当前操作表，按住 F1 快览，F2 重看引导。默认创意版，在「设置 → 首选项 → 外观」选择极简版，也可用 F6 快速切换。F10 打开菜单，空白处右键调整视图。工具取消优先。
- 中键环绕，Shift 加中键平移，滚轮缩放。F3 地面网格，Shift+F3 调间距，F5 统计，F7 循环场景基准、关闭、模型旁。两档身高均为 1.8 米，固定在初始地面，随相机投影，独立于模型变换。远景定位环仅标注位置。模型旁模式在初始包围盒外留出距离，极端视角仍可能投影交叠。
- FBX、OBJ、glTF/GLB、DAE、3DS 模型视图按 Shift+F5 开关整体尺寸。X 长、Y 高、Z 宽按当前世界轴对齐包围盒计算，旋转可能改变读数。设置中可选米、厘米、毫米、英寸或英尺。显示单位仅换算读数。无单位元数据时默认假定米，可单独改解释单位，带单位的模型以源数据为准。变换输入和专用视图保留原口径。
- 模型视图按 W 看白模，Z 看线框，B 切换双面，U 看 UV，V 看顶点色，Q 看角点法线，D 测距。J 查看关节，空格播放或暂停，Home 回静态。只按明确绑定查看贴图通道，不保证重现 DCC 着色。
- FBX 可用 N 和 G/R/S 调整整体预览，轴约束、回车确认、Esc 取消、Ctrl+Z 撤销。Ctrl+S/L 保存或读取 .facet 预览项目，仍需原 FBX。仅在开启受限写出时使用 Ctrl+E 另存新副本。仅验证部分 ASCII 7400、二进制 7400/7500 静态单网格正变换。复杂层级、蒙皮、剪切等不保证可写。不要覆盖原件。
- FBX 单图用 F8 白模、F9 材质、Ctrl+F9 顶点色。独立贴图视图 F4 查看直方图。快捷键按情境生效。

## 源码构建

通用工具为 CMake 3.24+、C/C++17 编译器和构建器。示例用 Ninja。Linux 桌面需 OpenGL 与 X11 开发包（X11、Xrandr、Xinerama、Xi、Xcursor、Xext、GL 等），Windows x64 已走 MinGW-w64 路线，未保证 MSVC。Python 3 用于部分测试和特定后端。首次配置会按固定 SHA256 获取 raylib 5.5，离线可传 -DFETCHCONTENT_SOURCE_DIR_RAYLIB=已核对的源码绝对路径。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
./build/Facet samples/tiles.fbx
```

Windows 最后一行改用 .\build\Facet.exe samples\tiles.fbx。只做解析测试可传 -DVIEWER=OFF。以下开关均可在配置时写成 -D名称=ON。开发库必须匹配目标架构。保留源目录供依赖脚本的可选模块使用。

|范围|能力和限制|
|---|---|
|核心模型|FBX、OBJ/MTL、glTF/GLB、3DS、VRML97。FBX 和 glTF 有常规片段和线性蒙皮。仅支持各格式子集，复杂表情、任意扩展、完整 PBR 不作保证。|
|几何与工程|STL、PLY、OFF/COFF、XYZ/XYZRGB、PCD，G-code、二维 DXF、KiCad PCB、Gerber/Excellon 基础子集。无设备控制、制造输出或重新铺铜。|
|按库检测|Expat 对应 X3D、DAE、AMF，3MF 和压缩 AMF 还需 libzip。PNG/JPEG 需 libpng 和 JPEG。TGA、BMP、RGBE HDR、DDS、KTX2 有内置子集，KTX2 Zstd 需对应库。|
|默认关闭|FACET_OCCT 对应 STEP/IGES，FACET_ALEMBIC 对应 Ogawa ABC，FACET_SVG 需 Expat/Cairo。FACET_OPENUSD 对应受限 USD/USDZ，FACET_EXR、FACET_BASIS 对应 EXR 与 Basis 转码，后三者按 Linux 隔离环境准备，详见各 src 子目录 CMake 约束。|
|独立开关|FACET_STATIC_FBX_SAVE 启用受限另存。FACET_SHELL_PREVIEW 构建实验缩略图组件。均默认关闭。|

## Windows 资源管理器缩略图

仅在自愿启用时，将同一可信构建的 FacetThumbSettings.exe、FacetThumbCtl.exe、FacetThumb.dll 和 FacetThumbWorker.exe 放在 Facet.exe 同级的 shell 子目录内。设置菜单选择“资源管理器缩略图设置”，或直接运行管理器。先查看当前用户下各格式的提供器和预演，取消不写入。只有明确需要时才应用并确认，不更改双击打开方式。

FBX 可选内嵌 PNG/JPEG 材质或白模，STL 仅白模。隔离流没有可信相对目录，外链贴图回退白模。管理器按 CLSID 和注册 DLL 文件名识别 Space Thumbnails，名称仅供参考。系统可能缓存旧图。停用时逐格式选择“关闭 Facet · 恢复原设置”，核对预演并确认；若原用户覆盖不存在，恢复后跟随当前系统提供器。遇冲突先保留组件并检查后来的关联变更。确认全部恢复后再移动或删除组件。未确认任何特定第三方管理器兼容性。

验证范围和安全自测见 CHECK.md。

## 主动生成本地贴图缩略图

在可信本地模型目录执行程序绝对路径加 `tiles.fbx --thumbnail preview.png --local-material`。支持同级 PNG/JPEG 和常规无压缩 24 位 BMP，不会覆盖，具体限制见 LOCAL-THUMB-113.md。此选项与 Explorer 的隔离流入口分开。
