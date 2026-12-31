// Test transport, one request on stdin, no files.
#include "wire.h"
#include <cstdio>
#include <vector>
int main(){
    preview::Header h{};
    if(fread(&h,1,sizeof h,stdin)!=sizeof h||!h.valid())return 2;
    std::vector<uint8_t> payload(std::max(h.length,4*h.width*h.width));
    if(fread(payload.data(),1,h.length,stdin)!=h.length||getchar()!=EOF)return 3;
    if(!preview::render(h,payload.data()))return 4;
    h.ready=1;
    auto bytes=4*h.width*h.width;
    return fwrite(&h,1,sizeof h,stdout)!=sizeof h||fwrite(payload.data(),1,bytes,stdout)!=bytes;
}
