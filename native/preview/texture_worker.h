#pragma once
#include "texture_cache.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace texture_cache {
// Only the worker touches Cache until shutdown. Results belong to a specific
// upload, never to a GL name which can be recycled before the job completes.
class Worker {
public:
    struct Job {
        Source source;
        bool repeatX=false,repeatY=false;
        std::atomic<bool> ready{false};
        Bytes pixels;
    };
    Cache cache;
    unsigned submitted=0,completed=0,failed=0;
    long long workUs=0;
    explicit Worker(const char* dir):cache(dir?dir:""){}
    ~Worker(){stop();}
    std::shared_ptr<Job> submit(Source&& input,bool x,bool y){
        auto job=std::make_shared<Job>();
        job->source=std::move(input);
        job->repeatX=x;job->repeatY=y;
        if(!thread.joinable())thread=std::thread([this]{run();});
        {
            std::lock_guard lock(mutex);
            if(stopping||queue.size()>=64)return {};
            queue.emplace_back(job);
        }
        ++submitted;
        wake.notify_one();
        return job;
    }
    void stop(){
        if(!thread.joinable())return;
        {
            std::lock_guard lock(mutex);
            stopping=true;
            queue.clear();
        }
        wake.notify_one();
        thread.join();
    }
private:
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::weak_ptr<Job>> queue;
    bool stopping=false;
    std::thread thread;
    void run(){
        for(;;){
            std::shared_ptr<Job> job;
            {
                std::unique_lock lock(mutex);
                wake.wait(lock,[&]{return stopping||!queue.empty();});
                if(stopping)return;
                job=queue.front().lock();
                queue.pop_front();
            }
            if(!job)continue;
            auto start=std::chrono::steady_clock::now();
            try{
                job->pixels=cache.get(job->source,job->repeatX,job->repeatY);
            }catch(const std::exception&){++failed;}
            Bytes{}.swap(job->source.rgba);
            workUs+=std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now()-start).count();
            ++completed;
            job->ready.store(true,std::memory_order_release);
        }
    }
};
}
