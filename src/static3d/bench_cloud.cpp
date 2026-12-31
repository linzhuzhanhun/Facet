// Optional Linux benchmark. Build separately from the desktop executable.
#include "view.h"
#include <chrono>
#include <iostream>
#include <sys/resource.h>
using Clock=std::chrono::steady_clock;
double ms(Clock::time_point t) {
    return std::chrono::duration<double,std::milli>(Clock::now()-t).count();
}
int main(int argc,char** argv) {
    if (argc!=2) return 1;
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(960,600,"Facet cloud benchmark");
    if (!IsWindowReady()) return 2;
    auto start=Clock::now();
    auto data=static3d::load(argv[1],".pcd");
    std::cout<<"parse_ms "<<ms(start)<<std::endl;
    if (data.vertices.size()!=1000000 || data.high[0]!=999 || data.high[1]!=999 ||
        data.vertices.back().color!=static3d::Color8{249,249,150,255}) return 3;
    {
        ui::Labels labels(Scene{});
        ui::current=labels.font;
        Controls ctl;
        ctl.vertex=true;
        static3d::Cloud cache;
        cache.reset(data.vertices.size());
        auto frame=[&](){
            BeginDrawing();
            ClearBackground(ui::background);
            static3d::draw(data,ctl,cache);
            EndDrawing();
        };
        start=Clock::now();
        frame();
        std::cout<<"first_draw_ms "<<ms(start)<<std::endl;
        for (int moving:{1,0}) {
            std::vector<double> times;
            for (int i=0;i<65;++i) {
                if (moving) ctl.execute(Command::Orbit,{4,0});
                auto t=Clock::now();
                frame();
                if (i>=5) times.push_back(ms(t));
            }
            std::sort(times.begin(),times.end());
            double sum=0;
            for (double t:times) sum+=t;
            std::cout<<(moving?"orbit":"idle")<<" fps "<<60000/sum
                     <<" median_ms "<<times[29]<<" p95_ms "<<times[56]<<std::endl;
        }
        rusage usage{};
        getrusage(RUSAGE_SELF,&usage);
        std::cout<<"peak_KiB "<<usage.ru_maxrss<<std::endl;
    }
    CloseWindow();
}
