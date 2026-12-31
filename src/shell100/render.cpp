#include "wire.h"
#include "../thumbnail/png.h"
#include "../static3d/data.h"
#include <sstream>

namespace preview {
static Scene readStl(const uint8_t* data,size_t size){
    std::istringstream stream(std::string(reinterpret_cast<const char*>(data),size));
    auto mesh=static3d::stl(stream);
    Scene scene;
    scene.corners.reserve(mesh.triangles.size()*3);
    for(auto tri:mesh.triangles)for(auto i:tri){
        auto p=mesh.vertices.at(i).p;
        scene.corners.push_back({p[0],p[2],-p[1]});
    }
    scene.attributes.resize(scene.corners.size());
    scene.surfaces.resize(mesh.triangles.size());
    return scene;
}

// Only the explicit base texture binding is eligible. Never resolve an FBX
// string through the filesystem, even for a path reported by IStream::Stat.
static bool embeddedOnly(Scene& s){
    std::vector<bool> used(s.textures.size());
    bool any=false;
    for(auto& f:s.surfaces)if(f.texture>=0){
        auto& t=s.textures.at(f.texture);
        if(!f.uv || !t.embedded || !t.bytes || !t.size || t.unresolvedOpacity)return false;
        used[f.texture]=true;
        any=true;
    }
    for(size_t i=0;i<used.size();i++){
        auto& t=s.textures[i];
        if(!used[i])t={};
        t.embedded=true;
        t.path.clear(); // decoder accepts PNG/JPEG magic only
    }
    return any;
}

static bool paint(Scene& s,bool material,std::vector<Color>& image){
    Scene empty;
    View v(s);
    thumb::Budget budget{16u<<20,8u<<20};
    if(material && embeddedOnly(s)){
        maps::Bank bank(s,"",&budget);
        bool complete=true;
        for(auto& f:s.surfaces)if(f.texture>=0&&!bank.items.at(f.texture).texture.id)complete=false;
        if(complete && thumb::drawPixels(s,v,true,thumb::Style::Material,bank,image)==thumb::Result::Ok)
            return true;
    }
    maps::Bank white(empty,"");
    return thumb::drawPixels(s,v,true,thumb::Style::White,white,image)==thumb::Result::Ok;
}

bool render(Header req,uint8_t* data)try{
    if(!req.valid()||!data)return false;
    Scene scene=req.kind==Stl?readStl(data,req.length):loadFbxStream(data,req.length);
    for(auto p:scene.corners)
        if(std::max({std::abs(p.x),std::abs(p.y),std::abs(p.z)})>1e12)return false;
    SetTraceLogLevel(LOG_NONE);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(32,32,"Facet thumbnail");
    if(!IsWindowReady())return false;
    struct Close{~Close(){CloseWindow();}} close;
    if(!IsWindowHidden())return false;
    std::vector<Color> pixels;
    if(!paint(scene,req.kind==FbxAuto,pixels))return false;
    static_assert(side==thumb::side);
    // Straight RGBA to top-down premultiplied BGRA. Average in premultiplied space.
    unsigned n=req.width;
    for(unsigned y=0;y<n;y++)for(unsigned x=0;x<n;x++){
        uint64_t b=0,g=0,r=0,a=0,count=0;
        for(unsigned j=y*side/n;j<(y+1)*side/n;j++)
            for(unsigned i=x*side/n;i<(x+1)*side/n;i++){
                auto p=pixels[j*side+i];
                b+=p.b*p.a;g+=p.g*p.a;r+=p.r*p.a;a+=p.a;++count;
            }
        auto at=data+4*(y*n+x);
        auto avg=[&](uint64_t v){return uint8_t((v+count*127)/(count*255));};
        at[0]=avg(b);at[1]=avg(g);at[2]=avg(r);at[3]=avg(a*255);
    }
    return premultiplied(data,n);
}catch(...){return false;}
}
