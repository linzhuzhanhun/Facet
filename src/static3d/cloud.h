#pragma once
#include "data.h"
#include "../input.h"

namespace static3d {
// Fixed desktop viewport. One depth-tested image per camera state, one
// texture upload on change. Preserve original double coordinates in Data.
class Cloud {
    static constexpr int width=960,height=600;
    std::vector<Color> pixels;
    std::vector<float> depth;
    Texture2D texture{};
    Vector3 previous{},target{};
    int size=2,lastSize=0;
    bool rgb=false;
public:
    Cloud()=default;
    Cloud(const Cloud&)=delete;
    Cloud& operator=(const Cloud&)=delete;
    ~Cloud() {release();}
    void release() {
        if (texture.id && IsWindowReady()) UnloadTexture(texture);
        texture={};
        std::vector<Color>().swap(pixels);
        std::vector<float>().swap(depth);
        lastSize=0;
    }
    void reset(size_t count) {
        lastSize=0;
        size=count<1000?5:count<100000?3:1;
    }
    int pointSize() const {return size;}
    void poll() {
        auto hit=[](int k){return actions::formatKey(k)||IsKeyPressedRepeat(k);};
        if (hit(KEY_EQUAL)||hit(KEY_KP_ADD)) size=std::min(9,size+1);
        if (hit(KEY_MINUS)||hit(KEY_KP_SUBTRACT)) size=std::max(1,size-1);
    }
    void draw(const Data& d,const Controls& ctl,Color background) {
        auto cam=ctl.camera();
        bool colors=d.colored && ctl.vertex;
        auto same=[](Vector3 a,Vector3 b){return a.x==b.x && a.y==b.y && a.z==b.z;};
        if (!texture.id || size!=lastSize || rgb!=colors ||
            !same(previous,cam.position) || !same(target,cam.target)) {
            pixels.assign(width*height,background);
            depth.assign(width*height,1000.f);
            auto forward=Vector3Normalize(Vector3Subtract(cam.target,cam.position));
            auto right=Vector3Normalize(Vector3CrossProduct(forward,cam.up));
            auto up=Vector3CrossProduct(right,forward);
            float focal=height*.5f/std::tan(cam.fovy*DEG2RAD*.5f);
            Vec center;
            double span=0;
            for (int k=0;k<3;++k) {
                center[k]=d.low[k]+(d.high[k]-d.low[k])*.5;
                span=std::max(span,d.high[k]-d.low[k]);
            }
            if (span==0) span=1;
            for (const auto& v:d.vertices) {
                auto axis=[&](int k){return float((v.p[k]-center[k])/span);};
                Vector3 delta=Vector3Subtract({axis(0),axis(1),axis(2)},cam.position);
                float z=Vector3DotProduct(delta,forward);
                if (!(z>.01f && z<1000)) continue;
                float x=width*.5f+focal*Vector3DotProduct(delta,right)/z;
                float y=height*.5f-focal*Vector3DotProduct(delta,up)/z;
                if (!(x>=-size && x<width+size && y>=-size && y<height+size)) continue;
                int left=int(std::floor(x))-size/2,top=int(std::floor(y))-size/2;
                Color c=colors?Color{v.color[0],v.color[1],v.color[2],255}:Color{150,206,226,255};
                for (int j=std::max(top,0);j<std::min(top+size,height);++j) {
                    for (int i=std::max(left,0);i<std::min(left+size,width);++i) {
                        int id=j*width+i;
                        if (z<depth[id]) {
                            depth[id]=z;
                            pixels[id]=c;
                        }
                    }
                }
            }
            if (!texture.id) texture=LoadTextureFromImage({pixels.data(),width,height,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
            else UpdateTexture(texture,pixels.data());
            previous=cam.position;
            target=cam.target;
            rgb=colors;
            lastSize=size;
        }
        DrawTexture(texture,0,0,WHITE);
    }
};
}
