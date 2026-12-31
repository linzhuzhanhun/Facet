#pragma once
#include "wire.h"
namespace preview {
constexpr uint64_t deadlineMs=4000;
enum class ReadResult {ok,failed,tooLarge,timeout,empty};
// A caller-provided synchronous Read can block. Check on BOTH sides of
// the call: never admit its late bytes or start a worker after expiry.
template<class Elapsed,class Read>
ReadResult readBounded(uint8_t* data,uint32_t& length,Elapsed elapsed,Read read){
    length=0;
    for(unsigned i=0;i<4096;i++){
        if(elapsed()>=deadlineMs)return ReadResult::timeout;
        uint8_t extra=0;
        uint32_t got=0,chunk=std::min(65536u,limit-length);
        bool eof=false;
        bool ok=read(chunk?data+length:&extra,chunk?chunk:1,got,eof);
        if(elapsed()>=deadlineMs)return ReadResult::timeout;
        if(!ok)return ReadResult::failed;
        if(got>chunk)return ReadResult::tooLarge;
        length+=got;
        if(!got||eof)return length?ReadResult::ok:ReadResult::empty;
    }
    return ReadResult::timeout;
}
}
