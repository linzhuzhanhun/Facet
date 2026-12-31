#pragma once
#include <string>
#include <map>
namespace zh {
// Single source for UI copy and font coverage. Asset names remain verbatim.
inline std::string corpus;
inline const char* add(const char* s) { corpus+=s; return s; }
inline const char *title=add("Facet  |  模型检查器"), *focus=add("F  聚焦"), *human=add("F7 人形"),
 *white=add("W  白模"), *wire=add("Z  线框"), *both=add("B  双面"), *inspect=add("I  检查"),
 *maps=add("T  贴图"), *colors=add("V  顶点色"), *normals=add("N  面法线"), *uv=add("U  UV 检查"),
 *light=add("左右方向键调灯    %i°"), *guide=add("中键  环绕      Shift + 中键  平移      滚轮  缩放"),
 *dropShort=add("拖入文件打开"), *drop=add("拖入模型、图片、图纸、点云或刀路"), *axis=add("源朝上轴  %s    /    视口  +Y"),
 *height=add("高度  %.6g 米    /    每单位 %.6g 米"), *unknown=add("高度  %.6g 个单位    /    比例未知"),
 *ref=add("人形参照  1.8 米"), *noRef=add("参照不可用"), *farRef=add("参照超出视野"),
 *separate=add("独立透明图通道不明，未应用 · T 查看"),
 *separateMissing=add("独立透明图不可用，未应用 · T 查看"),
 *inspectOpacity=add("独立透明图 · 仅检查，未应用"),
 *warning=add("贴图缺失 %i 张，另有 %i 张不可预览"), *noColors=add("没有顶点色"),
 *mesh=add("源网格"), *data=add("场景数据"), *rig=add("骨骼与动作"),
 *stats=add("控制点 %i      边 %i\n原始面 %i      三角面 %i\n实例 %i"),
 *meta=add("材质 %i      贴图 %i\nUV 集 %i      颜色集 %i\n骨骼 %i      动作 %i"),
 *skin=add("蒙皮 %i    骨骼簇 %i    权重 %i"), *keys=add("关键帧 %i"),
 *emptyRig=add("未发现骨骼或动作"), *texTitle=add("贴图清单"), *empty=add("没有贴图记录"),
 *unnamed=add("未命名"), *noLink=add("未连接材质"), *noPreview=add("无法预览"),
 *legend=add("%i × %i 像素     [ ] 切换贴图     0-4 切换通道"),
 *uvTitle=add("首套 UV    /    原始面 %i"), *uvNote=add("[ ] 切换面，橙色对应模型选面"),
 *noUV=add("没有可显示的 UV"), *bad=add("打开失败，请检查 FBX 文件内容和路径"),
 *fontError=add("未找到可用中文字体，请安装微软雅黑、宋体或 Noto Sans CJK"),
 *wrong=add("支持图片、FBX、OBJ、glTF、GLB、G-code、OFF、COFF、XYZ、XYZRGB、PCD 和 DXF，STEP / IGES 需 OCCT 版本"), *missing=add("找不到指定的文件"),
 *keep=add("，已保留原场景"), *clip=add("动作  %s    %.4g 秒"), *hierarchy=add("层级  %s");
inline const std::map<std::string,const char*> terms={
 {"Base",add("基础色")},{"Normal",add("法线")},{"AO",add("烘焙 AO")},{"Metal",add("金属度")},
 {"Roughness",add("粗糙度")},{"Unknown",add("未知用途")},{"Other",add("其他")},
 {"AmbientColor",add("环境色")},{"ReflectionColor",add("反射色")},
 {"TransparentColor",add("透明颜色（仅检查）")},
 {"TransparencyFactor",add("透明因子")},{"Emission",add("自发光")},{"Specular",add("高光")},{"Opacity",add("不透明度")},
 {"Embedded",add("内嵌")},{"Local",add("本地")},{"Missing",add("缺失")},{"No file",add("无文件")},
 {"Blocked path",add("路径受限")},{"Outside folder",add("目录外")},{"Blocked link",add("链接受限")},
 {"Read failed",add("读取失败")},{"Decode failed",add("解码失败")},{"GPU error",add("显存错误")},
 {"Path error",add("路径错误")},{"Empty / too large",add("空或过大")},{"Unsupported",add("格式未支持")},
 {"Loose video",add("独立媒体资源")}
};
inline std::string translate(const std::string& key) {
    auto pos=key.find(" / ");
    if (pos!=std::string::npos) return translate(key.substr(0,pos))+" / "+translate(key.substr(pos+3));
    auto it=terms.find(key);
    return it==terms.end()?key:it->second;
}
}
