#pragma once
// Only included in an isolated copy of the Windows x64 A32 interface.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <unordered_set>

namespace jitlab {
using U=unsigned long long;
inline U now(){
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct Step {
    U firstNs=0,againNs=0,evictNs=0,bytes=0,runNs=0;
    unsigned lookups=0,hits=0,fresh=0,again=0,clears=0;
};
struct Trace {
    Step step;
    std::vector<Step> rows;
    std::unordered_set<U> seen;
    std::vector<std::pair<unsigned,U>> compiled;
    std::vector<U> plan;
    unsigned next=0,stop=0,lastTick=0,slices=0;
    U cost=0,peak=0;
    Trace(){
        rows.reserve(5000);seen.reserve(100000);compiled.reserve(100000);
        const char* path=std::getenv("RD_JIT_WARM");
        if(!path)return;
        const char* begin=std::getenv("RD_FIXED_BEGIN");
        const char* end=std::getenv("RD_FIXED_END");
        if(!begin || !end)std::abort();
        stop=unsigned(std::strtoul(begin,nullptr,10));
        const auto through=std::strtoul(end,nullptr,10);
        auto* file=std::fopen(path,"rb");
        if(!file)std::abort();
        unsigned frame=0;U key=0;
        while(std::fscanf(file,"%u %16llx",&frame,&key)==2){
            if(frame>=stop && frame<=through)plan.push_back(key);
            if(plan.size()>100000)std::abort();
        }
        if(!std::feof(file) || plan.empty())std::abort();
        std::fclose(file);
    }
    // Same thread, between runs, after initialization. No guest instructions
    // execute here. The time limit is soft: one compilation cannot be split.
    template<class Compile> void warm(Compile compile){
        const unsigned tick=unsigned(rows.size()+1);
        if(next==plan.size() || tick<2 || tick>=stop || tick==lastTick)return;
        lastTick=tick;
        const auto start=now();
        do{compile(plan[next++]);}while(next<plan.size() && now()-start<1000000);
        const auto elapsed=now()-start;
        ++slices;cost+=elapsed;peak=std::max(peak,elapsed);
    }
    void record(U key,U ns,U bytes){
        if(seen.insert(key).second){
            step.firstNs+=ns;++step.fresh;
            compiled.emplace_back(unsigned(rows.size()+1),key);
        }else{
            step.againNs+=ns;++step.again;
        }
        step.bytes+=bytes;
    }
};
static thread_local Trace trace;
}
extern "C" void rd_jit_time(unsigned long long ns){
    jitlab::trace.step.runNs=ns;
}
extern "C" void rd_jit_tick(unsigned tick,bool done){
    auto& t=jitlab::trace;
    if(t.rows.size()+1!=tick)std::abort();
    t.rows.push_back(t.step);t.step={};
    if(!done)return;
    std::fprintf(stderr,"WARM planned=%zu visited=%u slices=%u last=%u totalUs=%llu peakUs=%llu\n",
                 t.plan.size(),t.next,t.slices,t.lastTick,t.cost/1000,t.peak/1000);
    unsigned i=0;
    for(const auto& s:t.rows){
        std::fprintf(stderr,"JIT tick=%u lookups=%u hits=%u fresh=%u again=%u firstNs=%llu againNs=%llu clearNs=%llu clears=%u bytes=%llu runNs=%llu\n",
            ++i,s.lookups,s.hits,s.fresh,s.again,s.firstNs,s.againNs,s.evictNs,s.clears,s.bytes,s.runNs);
    }
    if(const char* file=std::getenv("RD_JIT_RECORD")){
        if(auto* out=std::fopen(file,"wb")){
            for(auto [frame,key]:t.compiled)std::fprintf(out,"%u %016llx\n",frame,key);
            std::fclose(out);
        }else std::abort();
    }
}
