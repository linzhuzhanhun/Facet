#pragma once
#include "model.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <optional>

namespace usd {
struct Result {
    uint64_t id=0;
    double time=0;
    std::shared_ptr<Session> session;
    std::shared_ptr<Model> frame;
    std::exception_ptr error;
    bool cached=false;
};

// One consumer serializes all Session operations. No raylib calls off the UI thread.
class Queue {
    struct Job {
        uint64_t id;
        std::string path;
        std::shared_ptr<Session> session;
        double time;
    };
    std::mutex mutex;
    std::condition_variable wake;
    uint64_t generation=0;
    bool closing=false;
    std::atomic_bool interrupt{false};
    std::optional<Job> pending;
    std::optional<Result> ready;
    std::thread worker;
    void loop();
    uint64_t post(Job job);
public:
    ~Queue();
    uint64_t open(const std::string& path) {return post({0,path,nullptr,0});}
    uint64_t sample(std::shared_ptr<Session> s,double time) {return post({0,{},std::move(s),time});}
    void discard(bool changingFile=false);
    std::optional<Result> take();
};
}
