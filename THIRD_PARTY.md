# 归属与依赖

Facet 自主代码使用 MIT 许可证，见 LICENSE。下列依赖分别适用各自许可。

- vendor/ufbx.c、ufbx.h 为 ufbx 0.17.1，保留 vendor/LICENSE，采用 MIT 选项。vendor/cgltf.h 1.15 保留 MIT 和内含解析器声明，含链接声明及插值校验调整。
- src/raster/third_party/bc6.inl、bc7.inl 为 bcdec 摘取，保留文件内 MIT、作者与修改说明。测试用 BC6H、BC7、DFD 数值分别参照 Mesa 读回、Pillow BCN 与 Khronos KTX-Software dfdutils 输出，未附这些工具。
- raylib 5.5 由构建取得，保留 vendor/raylib-LICENSE 和 notices 下 GLFW、Khronos、stb 声明。Windows Shell 通过系统 COM 和 Win32 API 工作。系统字体按名称使用，未附字体文件。
- 继承原样例说明，samples 目录中的自制 FBX 和贴图按 [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) 提供，范围不含生成脚本、源码或其他测试数据。
- 源码未捆绑 Expat、libzip、libpng、JPEG、Zstd、OCCT、Alembic、Cairo、OpenUSD、OpenEXR、KTX 或运行时。二进制分发须按实际链接清单另核对 MIT、BSD、zlib、IJG、libpng、LGPL 及例外、MPL、修改版 Apache 条款等。尤其检查 raylib 内嵌组件、MinGW 运行时和线程库、可选 Python 组件、动态库替换及源码义务。本清单不能替代随二进制提供的完整通知。

Linux CMake 在构建目录生成带标记的 raylib 5.5 副本，改动 rcore.c 的初始化失败返回与 rcore_desktop_glfw.c 的窗口空指针检查，保留原许可，不改上游源码目录。更新 raylib 时须复核。
