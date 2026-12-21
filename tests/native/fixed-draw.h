#pragma once
#include "../../native/preview/cadence.h"
#include "../../native/preview/motion_guard.h"
#include "../../native/preview/camera_turn.h"
#include <algorithm>
#include <cmath>

#include "capture-bench.h"
#include "../../native/preview/draw_stream.h"
#ifdef RD_TRACE_JIT
extern "C" void rd_jit_tick(unsigned tick,bool done);
#endif
// Windows lab only. Capture the render stream after validation; never call
// guest update/draw a second time. Hold no pointers to mutable guest arrays.
struct FixedDraw : DrawStream {
    FixedDraw(){
        allowTurns=std::getenv("RD_NO_TURN_BLEND")==nullptr;
        if(auto s=std::getenv("RD_PRESENT_HZ"))timing=Cadence(std::strtoul(s,nullptr,10));
        if(auto s=std::getenv("RD_FIXED_BEGIN"))first=std::strtoul(s,nullptr,10);
        if(auto s=std::getenv("RD_FIXED_END"))last=std::strtoul(s,nullptr,10);
        if(auto s=std::getenv("RD_TEST_DIFF"))injectMismatch=std::strtoul(s,nullptr,10);
        if(auto s=std::getenv("RD_TEST_CUT"))injectCut=std::strtoul(s,nullptr,10);
        if(auto s=std::getenv("RD_TEST_SKIP"))injectSkip=std::strtoul(s,nullptr,10);
        if(auto s=std::getenv("RD_PIXEL_PROBE"))probe=std::strtoul(s,nullptr,10);
        if(auto s=std::getenv("RD_PROBE_REPEATS"))probeRepeats=std::min(128ul,std::strtoul(s,nullptr,10));
        if(bench.enabled && (first<2 || last<first || injectMismatch || probeRepeats))
            throw std::runtime_error("benchmark requires a clean window after start");
    }
    // This offscreen sink consumes real pixel buffers. Counters are not wall-clock FPS.
    void advance(const Cadence::View& slot){
        if(slot.timeNs<=lastNs || slot.number!=uint64_t(outputs)+1)
            throw std::runtime_error("nonmonotonic presentation");
        lastNs=slot.timeNs;++outputs;
    }
    void consume(const Cadence::View& slot,const std::vector<unsigned>& pixels){
        advance(slot);
        if(previous==pixels)++duplicates;
        previous=pixels;
    }
    template<class G> void finish(G& g){
        if(active()){
            const auto finishStart=bench.enabled?CaptureBench::now():0;
            ++frames;
            const auto batch=timing.advance();
            const size_t pixels=size_t(g.width)*g.height;
            std::vector<unsigned> reference(bench.fast?0:pixels),restored;
            std::array<std::vector<unsigned>,2> mixed;
            auto read=[&](auto& buf){
                CaptureBench::Measure duration(bench.read,bench.enabled);
                ++bench.reads;
                glReadPixels(0,0,g.width,g.height,GL_RGBA,GL_UNSIGNED_BYTE,buf.data());
                if(glGetError()!=GL_NO_ERROR)throw std::runtime_error("readback failed");
            };
            if(g.framebuffer)throw std::runtime_error("no final framebuffer");
            if(!bench.fast)read(reference);
            auto stage=[&](unsigned i){
                if(bench.fast || bench.audit)bench.stage(i,g.width,g.height);
            };
            auto original=[&]{
                for(unsigned i=0;i<batch.count;++i){
                    stage(i);
                    if(bench.fast)advance(batch.views[i]);
                    else{
                        bench.check(i,g.width,g.height,reference);
                        consume(batch.views[i],reference);
                        if(previous!=reference)throw std::runtime_error("unsafe fallback");
                    }
                    ++originalOnly;
                }
                held+=batch.count-1;
            };
            if(quarantine || !allowed || list.empty()){
                if(quarantine)++quarantined;
                else{
                    ++skips;
                    std::fprintf(stderr,"SKIP tick=%u %s\n",tick,reason.c_str());
                }
                history.clear();
                original();
            }else if(!prepare()){
                // This unmodified frame becomes the first sample on the new side.
                original();
                history.swap(current);
            }else{
                unsigned delta=0;
                // Rates like 89 Hz can place two fractional views in one tick.
                // Audit keeps both until the unmodified replay passes its control.
                bool replayed=false;
                for(unsigned j=0;j<batch.count;j++){
                    auto slot=batch.views[j];
                    if(slot.weight!=slot.denominator && blendCount){
                        replay(g,slot.alpha());
                        if(!arcs.empty())++turnViews;
                        replayed=true;
                        stage(j);
                        if(bench.fast)continue;
                        mixed[j].resize(pixels);
                        read(mixed[j]);
                        for(size_t i=0;i<pixels;i++)delta+=mixed[j][i]!=reference[i];
                    }
                }
                // Render the original geometry again, restoring all original matrices.
                if(bench.fast){
                    if(replayed)replay(g,1);
                    for(unsigned j=0;j<batch.count;j++){
                        const auto& slot=batch.views[j];
                        if(!blendCount || slot.weight==slot.denominator)stage(j);
                        advance(slot);
                    }
                    history.swap(current);
                }else{
                    restored.resize(pixels);
                    replay(g,1);read(restored);
                    if(probe==tick || restored!=reference){
                        auto hash=[&](const auto& v){
                            return (unsigned long long)texelFingerprint(
                                reinterpret_cast<const uint8_t*>(v.data()),g.width*sizeof(unsigned),g.height,g.width*sizeof(unsigned));
                        };
                        std::fprintf(stderr,"PROBE tick=%u reference=%llx control=%llx bytes=%zu commands=%zu\n",
                            tick,hash(reference),hash(restored),payload,list.size());
                        if(probe==tick && probeRepeats){
                            // Diagnostic only. Preserve the first failing control even if a later
                            // draw happens to match. Never retry a candidate into acceptance.
                            std::vector<unsigned> other(pixels);
                            std::unordered_map<uint64_t,unsigned> counts;
                            for(unsigned i=0;i<probeRepeats;i++){
                                replay(g,1);read(other);++counts[hash(other)];
                                if(restored==reference && other!=reference)restored=other;
                            }
                            for(auto [key,count]:counts)std::fprintf(stderr,"REPEAT tick=%u hash=%llx n=%u\n",
                                tick,(unsigned long long)key,count);
                            if(reference!=restored && std::getenv("RD_TRACE_STAGE")){
                                auto pos=std::mismatch(reference.begin(),reference.end(),restored.begin()).first-reference.begin();
                                unsigned only=0;
                                if(auto s=std::getenv("RD_STAGE_DRAW"))only=std::strtoul(s,nullptr,10);
                                using Mode=DrawProbe::Mode;
                                for(auto mode:{Mode::After,Mode::Barrier,Mode::Split}){
                                    if(!only && mode!=Mode::After)break;
                                    DrawProbe trace;
                                    trace.only=only;trace.mode=mode;
                                    trace.x=pos%g.width;trace.y=pos/g.width;
                                    for(;trace.pass<probeRepeats;trace.pass++){
                                        trace.cursor=trace.ordinal=0;
                                        replay(g,1,&trace);
                                    }
                                    trace.report();
                                }
                            }
                        }
                    }
                    bool injected=tick==injectMismatch;
                    if(injected && restored==reference){
                        if(!delta)throw std::runtime_error("inactive fault fixture");
                        restored[0]^=1; // host readback only; no guest writes
                    }else injected=false;
                    if(restored!=reference){
                        size_t mismatch=0,head=0;
                        for(size_t i=0;i<pixels;i++)if(restored[i]!=reference[i]){
                            if(!mismatch)head=i;
                            ++mismatch;
                        }
                        std::fprintf(stderr,"DIFF pixels=%zu at=%zu,%zu expected=%08x actual=%08x mixed=%08x\n",
                            mismatch,head%g.width,head/g.width,reference[head],restored[head],mixed[0].empty()?reference[head]:mixed[0][head]);
                        std::fprintf(stderr,"REJECT tick=%u injected=%d candidatePixels=%u\n",tick,int(injected),delta);
                        ++rejected;quarantine=true;
                        history.clear();
                        original();
                        // Fail the regression on any unexpected difference, even after fallback.
                        if(!injected)unexpected=tick;
                    }else{
                        for(unsigned j=0;j<batch.count;j++){
                            auto slot=batch.views[j];
                            if(mixed[j].empty())stage(j);
                            const auto& output=mixed[j].empty()?reference:mixed[j];
                            bench.check(j,g.width,g.height,output);
                            consume(slot,output);
                        }
                        ++identical;
                        if(delta && blendCount)changed++;
                        if(frames<=4 || tick%30==0)std::fprintf(stderr,"VIEW %u mix=%u changed=%u bytes=%zu\n",tick,blendCount,delta,payload);
                        history.swap(current);
                    }
                }
            }
            bench.bytes+=bench.legacy?0:vertices.used;
            resetCommands();
            if(bench.enabled)bench.sample(tick,finishStart);
            if(tick==last){
                std::fprintf(stderr,"MOTION turns=%u fractional=%u\n",turns,turnViews);
                if(flushAbove)std::fprintf(stderr,"SUBMIT above=%u flushes=%u\n",flushAbove,flushes);
                if(bench.legacy)bench.bytes=bench.raw;
                if(bench.enabled)bench.report(frames,outputs);
                std::fprintf(stderr,"%s hz=%u ticks=%u views=%u exact=%u moved=%u skips=%u held=%u duplicates=%u lastNs=%llu cuts=%u ambiguous=%u rejected=%u quarantine=%u originals=%u\n",
                    bench.fast?"STAGED":"FIXED",
                    timing.hz,frames,outputs,identical,changed,skips,held,duplicates,(unsigned long long)lastNs,cuts,ambiguous,rejected,quarantined,originalOnly);
                if(unexpected)throw std::runtime_error("pixel mismatch tick="+std::to_string(unexpected));
            }
        }
#ifdef RD_TRACE_JIT
        if(tick<=last)rd_jit_tick(tick,tick==last);
#endif
        if(bench.enabled && tick+1==first)bench.begin();
        ++tick;
    }
};
