// Optional Linux benchmark. Link separately with facet_cad and raylib.
#include "view.h"
#include <chrono>
#include <iostream>
#include <sys/resource.h>
#include <stdexcept>
using Clock=std::chrono::steady_clock;
double ms(Clock::time_point t) {return std::chrono::duration<double,std::milli>(Clock::now()-t).count();}
int main(int argc,char** argv) {
    if (argc!=2 && argc!=3) return 1;
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(960,600,"Facet CAD benchmark");
    if (!IsWindowReady()) return 2;
    {
        cad::View v(argv[1]);
        ui::current=v.labels.font;
        auto& m=v.m;
        // Reuse the cylindrical definition from fixture.step in a 64x64 array.
        auto it=std::find_if(m.nodes.begin(),m.nodes.end(),[&](auto& n){
            return n.part>=0 && m.parts[n.part].mesh.faces==3;
        });
        if (it==m.nodes.end()) throw std::runtime_error("expected fixture.step");
        auto pin=*it;
        auto& mesh=m.parts[pin.part].mesh;
        m.nodes.clear();
        for (int i=0;i<4096;++i) {
            auto n=pin;
            n.end=i+1;
            n.depth=0;
            for (int k=0;k<2;++k) {
                double offset=(k?i/64:i%64)*16.;
                n.matrix[k][3]+=offset;
                n.low[k]+=offset;
                n.high[k]+=offset;
            }
            m.nodes.push_back(n);
        }
        m.low=m.nodes.front().low;
        m.high=m.nodes.back().high;
        m.instances=m.solids=m.shells=4096;
        m.faces=4096*mesh.faces;
        m.triangles=4096*mesh.triangles.size();
        v.frame=cad::Frame(m);
        Controls c;
        v.nav.preset(c,cad::Navigation::Front);
        std::cout<<"instances "<<m.instances<<" stored "<<mesh.triangles.size()<<" displayed "<<m.triangles<<std::endl;
        auto start=Clock::now();
        for(int i=0;i<500;++i) {
            int id=(i*71)%4096;
            auto& n=m.nodes[id];
            cad::Sight ray{{n.low[0]+5,n.low[1]+6,100},{0,0,-1}};
            auto hit=cad::pick(m,ray,{2,37.,false});
            if(hit.id!=id || std::abs(hit.point[2]-27.7)>1e-5) throw std::runtime_error("pick mismatch");
        }
        std::cout<<"pick_ms "<<ms(start)/500<<std::endl;
        // Optional second argument is a prefix for uncompressed RGBA comparisons.
        const char* names[]={"static","orbit","moving","focus","visibility"};
        for(int mode=0;mode<5;++mode) {
            c=Controls{};
            v.nav.preset(c,cad::Navigation::Front);
            if(mode==3) v.nav.focus(c,v.frame,m.nodes[2080]);
            std::vector<double> times;
            for(int i=0;i<9;++i) {
                v.plane={2,mode==2?33.+i:37.,false};
                if(mode==1) {v.nav.axis=cad::Navigation::Free; c.yaw=.08f*i;}
                if(mode==4) {
                    for(int j=0;j<2048;++j) m.nodes[j].visible=i%2==0;
                    if(argc==3 && i>=4) v.plane.reverse=true;
                    if(argc==3 && i>=6) v.plane={0,m.low[0]+510.,true};
                    if(argc==3 && i==8) v.plane={};
                }
                auto t=Clock::now();
                BeginDrawing();
                ClearBackground(ui::background);
                v.draw(c);
                if(argc==3) {
                    rlDrawRenderBatchActive();
                    Image im=LoadImageFromScreen();
                    auto path=std::string(argv[2])+names[mode]+std::to_string(i);
                    if(!SaveFileData(path.c_str(),im.data,GetPixelDataSize(im.width,im.height,im.format)))
                        throw std::runtime_error("capture");
                    UnloadImage(im);
                }
                EndDrawing();
                if(i>=2) times.push_back(ms(t));
            }
            std::sort(times.begin(),times.end());
            std::cout<<names[mode]<<" median_ms "<<times[3]<<std::endl;
        }
        rusage usage{};
        getrusage(RUSAGE_SELF,&usage);
        std::cout<<"peak_KiB "<<usage.ru_maxrss<<std::endl;
    }
    CloseWindow();
}
