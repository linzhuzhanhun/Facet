#include "read_budget.h"
#include <chrono>
#include <thread>
#include <iostream>
#include <vector>
using namespace preview;
int main(){
    std::vector<uint8_t> data(limit);
    uint32_t n=0;
    auto run=[&](uint32_t bytes,uint32_t step,uint64_t delay){
        uint64_t elapsed=0;
        return readBounded(data.data(),n,[&]{return elapsed;},
            [&](uint8_t*,uint32_t request,uint32_t& got,bool& eof){
                elapsed+=delay;
                got=std::min({request,step,bytes});bytes-=got;
                eof=!bytes&&got<request;return true;
            });
    };
    if(run(limit,65536,1)!=ReadResult::ok||n!=limit||
       run(limit+1,65536,1)!=ReadResult::tooLarge||run(0,1,0)!=ReadResult::empty||
       run(5000,1,0)!=ReadResult::timeout||run(35,9,1000)!=ReadResult::timeout||
       run(35,9,999)!=ReadResult::ok||n!=35)return 1;
    std::chrono::steady_clock::time_point start;
    unsigned calls=0;
    auto late=readBounded(data.data(),n,[&]()->uint64_t{
        if(!calls){start=std::chrono::steady_clock::now();return int64_t(3999); }
        return 3999+std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now()-start).count();
    },[&](uint8_t*,uint32_t,uint32_t& got,bool& eof){
        ++calls;
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
        got=4;eof=true;return true;
    });
    if(late!=ReadResult::timeout||n||calls!=1)return 2;
    std::cout<<"24 MiB exact/overflow, empty, call cap, late partial/EOF rejected after return\n";
}
