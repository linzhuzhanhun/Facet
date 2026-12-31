#include "wire.h"
int main(){
    using namespace preview;
    Header in{magic,FbxAuto,1,limit,0};
    Header response=in;
    if(!in.valid()||response.matches(in))return 1;
    response.ready=1;
    if(!response.matches(in)||response.valid())return 2;
    for(auto field:{&Header::tag,&Header::kind,&Header::width,&Header::length,&Header::ready}){
        auto bad=response;
        ++(bad.*field);
        if(bad.matches(in))return 3;
    }
    uint8_t p[]={127,2,3,127};
    if(!premultiplied(p,1)||premultiplied(p,0)||premultiplied(p,side+1))return 4;
    p[0]=128;
    if(premultiplied(p,1))return 5;
    memset(p,0,sizeof p);
    return premultiplied(p,1)?6:0;
}
