#include "queue.h"
#include <iostream>
#include <chrono>
using Clock=std::chrono::steady_clock;
void require(bool ok) {if(!ok) throw std::runtime_error("USD queue test failed");}
usd::Result wait(usd::Queue& q,uint64_t id) {
    auto end=Clock::now()+std::chrono::seconds(24);
    while(Clock::now()<end) {
        if(auto r=q.take()) {
            require(r->id==id);
            return std::move(*r);
        }
        std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
    throw std::runtime_error("response deadline");
}
int main() {
    usd::Queue q;
    auto result=wait(q,q.open("motion.usdc"));
    require(result.frame && result.time==101);
    auto s=result.session;
    uint64_t id=0;
    double worst=0;
    for(int i=0;i<2000;++i) {
        auto start=Clock::now();
        id=q.sample(s,101+(i%25));
        worst=std::max(worst,std::chrono::duration<double,std::milli>(Clock::now()-start).count());
    }
    auto last=wait(q,id);
    require(last.frame && last.time==125 && last.frame->mesh.high[0]==10);
    std::cout<<"2000 posts max_ms "<<worst<<" total reads incl open "<<s->reads<<std::endl;
    int hits=0;
    for(int i=0;i<40;++i) {
        auto r=wait(q,q.sample(s,i%2?109:125));
        require(r.frame && r.time==(i%2?109:125));
        hits+=r.cached;
    }
    require(hits>=39);
    std::cout<<"alternating hits "<<hits<<"/40"<<std::endl;
    q.sample(s,105);
    q.discard();
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    require(!q.take());
    q.open("motion.usdc");
    auto next=wait(q,q.open("broken.usda"));
    require(next.frame && next.session!=s);
    auto bad=wait(q,q.sample(next.session,109));
    require(bad.error && !bad.frame);
    auto good=wait(q,q.sample(next.session,117));
    require(good.frame && good.frame->mesh.triangles.size()==2);
    auto rejected=wait(q,q.open("external.usda"));
    require(rejected.error && !rejected.frame);
}
