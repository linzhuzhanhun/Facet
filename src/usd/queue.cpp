#include "queue.h"
namespace usd {
Queue::~Queue() {
    {
        std::lock_guard<std::mutex> hold(mutex);
        closing=true;
        interrupt=true;
    }
    wake.notify_one();
    if(worker.joinable()) worker.join();
}
uint64_t Queue::post(Job job) {
    std::lock_guard<std::mutex> hold(mutex);
    if(!worker.joinable()) worker=std::thread(&Queue::loop,this);
    if(!job.session) interrupt=true;
    job.id=++generation;
    ready.reset();
    pending=std::move(job);
    wake.notify_one();
    return generation;
}
void Queue::discard(bool changingFile) {
    std::lock_guard<std::mutex> hold(mutex);
    ++generation;
    pending.reset();
    ready.reset();
    // During scrubbing/pause drain the current packet to keep the protocol aligned.
    if(changingFile) interrupt=true;
}
std::optional<Result> Queue::take() {
    std::lock_guard<std::mutex> hold(mutex);
    std::optional<Result> out;
    out.swap(ready);
    return out;
}
void Queue::loop() {
    for(;;) {
        Job job;
        {
            std::unique_lock<std::mutex> hold(mutex);
            wake.wait(hold,[&]{return closing || pending.has_value();});
            if(closing) return;
            job=std::move(*pending);
            pending.reset();
            interrupt=false;
        }
        Result r;
        r.id=job.id;
        r.session=std::move(job.session);
        try {
            if(!r.session) {
                r.session=std::make_shared<Session>(job.path,&interrupt);
                job.time=r.session->begin;
            }
            r.time=job.time;
            auto hits=r.session->hits;
            r.frame=r.session->sample(r.time,&interrupt);
            r.cached=r.session->hits!=hits;
        } catch(...) {r.error=std::current_exception();}
        std::lock_guard<std::mutex> hold(mutex);
        if(!closing && generation==job.id) ready=std::move(r);
    }
}
}
