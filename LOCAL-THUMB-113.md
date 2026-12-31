# 单个 FBX 的同目录材质缩略图

仅限使用者明确授权、可信、无其他写入者的本地工作目录。使用可信位置的程序绝对路径，进程工作目录选为该模型所在目录。不要把不可信下载目录作为程序搜索路径，不要从网络挂载、云盘或他人能改写的目录运行。推荐准备干净的专属目录，仅放入已授权的 FBX 和贴图。调用例（命令中的程序路径需替换）

    /opt/Facet/Facet "小屋.fbx" --thumbnail "预览.png" --local-material
    C:\Apps\Facet\Facet.exe "小屋.fbx" --thumbnail "预览.png" --local-material --transparent

模型和输出参数均为单个文件名。输出固定 512×512，独占新建，不覆盖已有路径。退出码 0 成功（含白模），1 已存在，2 输入或图形初始化失败，3 渲染失败，4 写入失败。需可用 OpenGL 上下文。原 F9、--material 与批处理保持原行为，未获得本命令的同目录约束。

只取有 UV 的明确基础色绑定，支持内嵌或同级 PNG/JPEG，另支持同级 BMP（40 字节信息头，偏移 54，24 位无压缩 BGR）。拒绝子目录、上级目录、绝对路径、UNC、冒号、特殊设备名及链接。未知独立透明绑定、无可用纹理或任一必需底图失败时整体白模。不会搜索同名文件。缺失模型或超限模型拒绝。输入上限 24 MiB、展开 50 万三角面、128 个纹理及视频条目、贴图合计 16 MiB 和 8 Mi 像素，单边上限 8192。使用既有 ufbx 内存预算、材质绘制和 PNG 编码。

Linux 使用 openat2，拒绝跨挂载点及链接，仅允许常见本地文件系统类型。缺头文件或内核不支持时失败关闭。Windows 限本地固定硬盘，逐级检查工作目录并通过不跟随重解析点的句柄核验文件类型、链接数及长度。工作目录由调用者事先授权并保证稳定，不能抵御恶意并发替换父目录或伪装本地存储的后端。仅供主动调用，不作为隔离服务或对不可信目录的自动扫描器。

## Explorer 的边界

微软 [IThumbnailProvider](https://learn.microsoft.com/en-us/windows/win32/api/thumbcache/nn-thumbcache-ithumbnailprovider) 指明隔离的 IThumbnailCache 使用 IInitializeWithStream。[Initialize](https://learn.microsoft.com/en-us/windows/win32/api/propsys/nf-propsys-iinitializewithstream-initialize) 明确 ZIP 条目等流可以没有 Win32 路径。[STATSTG](https://learn.microsoft.com/en-us/windows/win32/api/objidl/ns-objidl-statstg) 的名称不能证明来源或目录授权。IInitializeWithFile/Item 无法为此标准路径补充授权。因此 provider/worker 继续只从流取内嵌图片，外链回退白模。未改注册、未关闭隔离，未适配第三方管理器。

## 复验

在 Linux 有显示或 Xvfb 环境，从源根执行 python3 src/thumbnail/test_local.py /absolute/path/Facet，需 Pillow。自制外链纯红 PNG 有 129611 个红像素，PNG、中文空格 JPEG、内嵌 FBX 分别与旧材质路径逐像素一致；缺失、损坏、超限、越界、子目录、硬链接及符号链接与白模一致。验证同名输出和源数据保护。另通过 6 项定向 CTest，Win64 MinGW 交叉链接通过，未上机验证 NTFS、重解析点或实际 Explorer。
