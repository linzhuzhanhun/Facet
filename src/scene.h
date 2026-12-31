#pragma once
#include <memory>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
struct Point { double x,y,z; };
struct RGBA { float r=1,g=1,b=1,a=1; };
struct Attribute { float u=0,v=0; RGBA color; };
enum class ImageAlpha { Legacy, Opaque, Connected };
struct Surface {
    RGBA base{.54f,.73f,.82f,1};
    int texture=-1;
    bool uv=false, colors=false;
    size_t faceId=0;
    ImageAlpha imageAlpha=ImageAlpha::Legacy;
};
struct TextureInfo {
    std::string path;
    bool embedded=false;
    std::string role;
    const unsigned char* bytes=nullptr; // borrowed from Scene.source
    size_t size=0;
    std::string bindings;
    bool unresolvedOpacity=false;
};
struct Clip { std::string name; double seconds; };
struct Scene {
    struct Binding { uint32_t node,corner; };
    std::vector<Binding> bindings; // FBX animation or map inspection, same order as corners
    std::string up;
    std::optional<double> metersPerUnit;
    size_t vertices{}, edges{}, faces{}, triangles{}, instances{};
    size_t materials{}, bones{}, skins{}, clips{}, uvSets{}, colorSets{};
    std::vector<TextureInfo> textures;
    size_t clusters{},weights{},keys{};
    std::vector<std::string> hierarchy;
    std::vector<Clip> actions;
    std::vector<size_t> uvFaces;
    std::vector<Point> corners; // Y-up world space, three per triangle
    std::vector<Attribute> attributes; // per triangle corner
    std::vector<Surface> surfaces; // per triangle
    std::shared_ptr<const void> source; // only the owning adapter interprets it
};
Scene loadFbx(const char* path,bool batch=false);
Scene loadFbxStream(const void* data,size_t size);
