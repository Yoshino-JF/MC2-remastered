#pragma once
#include <chrono>

// Desktop benchmark only. These two GPU slots represent the views for one
// logical tick, not a display queue. GL objects are freed before EGL teardown.
struct CaptureBench {
    using Clock=std::chrono::steady_clock;
    using U64=unsigned long long;
    static U64 now(){
        return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
    }
    struct Measure {
        U64& value;
        U64 start;
        Measure(U64& dst,bool enabled):value(dst),start(enabled?now():0){}
        ~Measure(){if(start)value+=now()-start;}
    };
    std::string mode=std::getenv("RD_BENCH")?std::getenv("RD_BENCH"):"";
    bool enabled=!mode.empty(),legacy=mode=="legacy",fast=mode=="gpu",audit=mode=="audit";
    U64 start=0,bytes=0,raw=0,capture=0,replay=0,read=0,submit=0;
    unsigned reads=0,staged=0,checked=0,replays=0,blends=0;
    U64 prior=0,priorCapture=0;
    struct SlowStep {unsigned tick; U64 total,before,capture,after;};
    std::vector<SlowStep> slow;
    std::vector<U64> intervals;
    GLuint views[2]{},target=0;
    std::vector<unsigned> verify;
    CaptureBench(){
        if(enabled && !legacy && mode!="packed" && !fast && !audit)
            throw std::runtime_error("unknown RD_BENCH mode");
    }
    void begin(){
        glFinish();start=prior=now();
    }
    void sample(unsigned tick,U64 finishStart){
        const auto end=now();
        intervals.push_back(end-prior);
        if(end-prior>=20000000)
            slow.push_back({tick,end-prior,finishStart-prior,capture-priorCapture,end-finishStart});
        priorCapture=capture;
        prior=end;
    }
    void release(){
        if(views[0])glDeleteTextures(2,views);
        if(target)glDeleteFramebuffers(1,&target);
        views[0]=views[1]=target=0;
    }
    void stage(unsigned index,int width,int height){
        Measure m(submit,true);
        GLint bound=0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);
        if(!views[0]){
            glGenTextures(2,views);
            for(auto id:views){
                glBindTexture(GL_TEXTURE_2D,id);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
            }
        }
        glBindTexture(GL_TEXTURE_2D,views[index]);
        glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,width,height);
        glBindTexture(GL_TEXTURE_2D,GLuint(bound));
        if(glGetError()!=GL_NO_ERROR)throw std::runtime_error("GPU stage failed");
        ++staged;
    }
    void check(unsigned index,int width,int height,const std::vector<unsigned>& expected){
        if(!audit)return;
        if(!target)glGenFramebuffers(1,&target);
        glBindFramebuffer(GL_FRAMEBUFFER,target);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,views[index],0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("incomplete GPU audit target");
        verify.resize(size_t(width)*height);
        glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,verify.data());
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        ++reads;
        if(glGetError()!=GL_NO_ERROR || verify!=expected)throw std::runtime_error("GPU slot mismatch");
        ++checked;
    }
    void report(unsigned ticks,unsigned outputs){
        glFinish();
        const U64 ns=now()-start;
        for(auto s:slow)std::fprintf(stderr,
            "SLOW tick=%u totalUs=%llu beforeUs=%llu captureUs=%llu finishUs=%llu\n",
            s.tick,s.total/1000,s.before/1000,s.capture/1000,s.after/1000);
        if(!start || !ticks || intervals.size()!=ticks || (fast && reads) || ((fast||audit) && staged!=outputs) ||
           (audit && checked!=outputs))throw std::runtime_error("invalid benchmark accounting");
        std::sort(intervals.begin(),intervals.end());
        auto percentile=[&](size_t pct){return intervals[(intervals.size()*pct+99)/100-1]/1000;};
        std::fprintf(stderr,"BENCH mode=%s ticks=%u views=%u wallUs=%llu captureUs=%llu replayUs=%llu readUs=%llu stageUs=%llu bytes=%llu raw=%llu reads=%u staged=%u checked=%u replays=%u blends=%u p50Us=%llu p95Us=%llu p99Us=%llu\n",
            mode.c_str(),ticks,outputs,ns/1000,capture/1000,replay/1000,read/1000,submit/1000,bytes,raw,reads,staged,checked,replays,blends,percentile(50),percentile(95),percentile(99));
    }
};
