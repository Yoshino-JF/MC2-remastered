#pragma once
// The producer owns guest memory and validates/copies its inputs. The single
// consumer owns EGL for its entire lifetime. At most one submitted frame can
// be outstanding while the next is being built. Queries are ordered fences.
struct RenderPipe {
    using Job=std::function<void(GL&)>;
    using Clock=std::chrono::steady_clock;
    GL& src;
    std::mutex mutex;
    std::condition_variable ready;
    Job job;
    std::exception_ptr error;
    bool busy=false,closing=false,partial=false,offscreen=false,high=true;
    unsigned sent=0,overlap=0,blocked=0,fences=0;
    uint64_t waitUs=0;
    Clock::time_point started;
    uint64_t buildNs=0,resourceNs=0,gateNs=0;
    unsigned samples=0,waits=0;
    std::string timing;
    std::unique_ptr<GL> gpu;
    std::thread worker;
    explicit RenderPipe(GL& front):src(front),worker([this]{run();}){}
    RenderPipe(const RenderPipe&)=delete;
    ~RenderPipe(){
        {std::lock_guard lock(mutex);closing=true;}
        ready.notify_all();
        worker.join();
    }
    void run() noexcept {
        Live* live=src.live;
        bool attached=false;
        try{
            if(live->attach){
                ensure(live->attach(live->user),"render thread attach");
                attached=true;
            }
            gpu=std::make_unique<GL>();
            auto& g=*gpu;
            g.live=live;g.width=src.width;g.height=src.height;
            g.logicalW=src.logicalW;g.logicalH=src.logicalH;
            g.viewport=g.scissor=src.viewport;
            g.snapshotOnly=true;
            g.init();g.textures.open(live->textures);
            for(;;){
                Job next;
                {
                    std::unique_lock lock(mutex);
                    ready.wait(lock,[&]{return closing || busy;});
                    if(!busy)break;
                    next=std::move(job);
                }
                next(g);
                {std::lock_guard lock(mutex);busy=false;}
                ready.notify_all();
            }
        }catch(...){
            {std::lock_guard lock(mutex);error=std::current_exception();busy=false;}
            ready.notify_all();
        }
        gpu.reset(); // release all GL objects and the context on their owner
        if(attached && live->detach)live->detach(live->user);
    }
    void idle(bool frame=false){
        std::unique_lock lock(mutex);
        if(busy){
            auto start=Clock::now();
            ready.wait(lock,[&]{return !busy;});
            if(frame){
                ++blocked;
                waitUs+=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();
            }
        }
        if(error)std::rethrow_exception(error);
    }
    void post(Job fn){
        {
            std::lock_guard lock(mutex);
            if(error)std::rethrow_exception(error);
            job=std::move(fn);busy=true;
        }
        ready.notify_one();
    }
    void sync(Job fn){idle();post(std::move(fn));idle();}
    void start(){
        sync([](GL&){});
        src.fixed.liveMode(true);
    }
    void begin(bool fast,uint64_t event){
        started=Clock::now();
        {std::lock_guard lock(mutex);if(busy)++overlap;}
        high=fast;
        src.fixed.drag.sample(event);
        offscreen=src.framebuffer!=0;
    }
    void suspend(){
        sync([](GL& g){g.fixed.invalidate();});
        src.fixed.invalidate();
        buildNs=resourceNs=gateNs=0;samples=waits=0;timing.clear();
    }
    // Only synchronous operations may borrow guest pointers. The producer
    // stays blocked until GL has consumed them, including output parameters.
    uint32_t immediate(std::string_view op,const uint32_t* a){
        auto t=Clock::now();
        ++fences;
        uint32_t value=0;
        auto& d=src.fixed;
        sync([&](GL& g){
            if(!d.list.empty())d.replay(g,1.f);
            g.snapshotOnly=false;
            g.memory=src.memory;
            if(op=="glDrawElements" || op=="glDrawArrays"){
                glBindBuffer(GL_ARRAY_BUFFER,0);
                for(auto& attr:d.arrays)if(!attr.buffer && attr.args[5])
                    DrawStream::point(attr.args,g.ptr(attr.args[5]));
                glBindBuffer(GL_ARRAY_BUFFER,g.array);
            }
            value=g.call(op,a);
            g.memory=nullptr;
            g.snapshotOnly=true;
            ensure(glGetError()==GL_NO_ERROR,"synchronous GLES operation");
            src.array=g.array;src.element=g.element;src.framebuffer=g.framebuffer;
            src.attribs=g.attribs;
        });
        d.resetCommands();
        partial=true;
        d.allowed=false; // still track bindings and newly queried uniforms
        d.record(src,op,a,value);
        d.allowed=true;
        if(started!=Clock::time_point{})
            resourceNs+=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-t).count();
        return value;
    }
    uint32_t dispatch(std::string_view op,const uint32_t* a){
        auto& d=src.fixed;
        auto* validated=DrawStream::supported(op);
        if(!validated || d.list.size()>=8192)return immediate(op,a);
        if(op=="glBindFramebuffer"){
            src.framebuffer=a[1];offscreen|=a[1]!=0;
        }else if(op=="glBindBuffer"){
            if(a[0]==GL_ARRAY_BUFFER)src.array=a[1];
            else if(a[0]==GL_ELEMENT_ARRAY_BUFFER)src.element=a[1];
        }else if(op=="glEnableVertexAttribArray" || op=="glDisableVertexAttribArray"){
            src.attribs.at(a[0]).enabled=op=="glEnableVertexAttribArray";
        }else if(op=="glVertexAttribPointer")src.attribute(a);
        else if(op=="glDrawElements")src.elements(a,true);
        else if(op=="glDrawArrays")src.validateArrays(a);
        const size_t prefix=d.list.size();
        d.record(src,op,a,0,validated);
        if(!d.allowed){
            d.list.resize(prefix);
            return immediate(op,a);
        }
        if(op=="glDrawElements" || op=="glDrawArrays")++src.draws;
        return 0;
    }
    void finish(){
        // idle() establishes exclusive access for the buffer exchange. History,
        // cadence, GPU resources and presentation counters stay on the consumer.
        auto handoff=Clock::now();
        auto before=blocked;
        idle(true);
        if(started!=Clock::time_point{}){
            buildNs+=std::chrono::duration_cast<std::chrono::nanoseconds>(handoff-started).count();
            gateNs+=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-handoff).count();
            waits+=blocked-before;
            started={};
            if(++samples==120){
                timing="\npipeUs end="+std::to_string(sent+1)+" n=120 logic="+
                    std::to_string((buildNs-std::min(buildNs,resourceNs))/120000)+
                    " sync="+std::to_string(resourceNs/120000)+" handoff="+std::to_string(gateNs/120000)+
                    " blocked="+std::to_string(waits);
                buildNs=resourceNs=gateNs=0;samples=waits=0;
            }
        }
        auto& d=src.fixed;
        auto& out=gpu->fixed;
        out.liveMode(high);
        out.list.swap(d.list);out.current.swap(d.current);
        out.uniforms.swap(d.uniforms);
        out.lastProjection.swap(d.lastProjection);
        std::swap(out.vertices,d.vertices);
        out.entry=d.entry;out.raster=d.raster;out.program=d.program;
        out.drag=d.drag;out.cleared=d.cleared;out.allowed=!partial;
        out.nearDraws=d.nearDraws;
        out.poseMapped=d.poseMapped;out.poseReordered=d.poseReordered;
        out.poseUnknown=d.poseUnknown;out.lastLayout=d.lastLayout;
        out.unknownNear=d.unknownNear;
        out.targetNs=src.live->deadline?src.live->deadline(src.live->user):0;
        out.deferred=!out.list.empty();
        d.resetCommands();
        ++d.tick;++sent;
        bool base=offscreen && !partial && high;
        partial=false;
        post([base](GL& g){
            auto& f=g.fixed;
            if(g.live->attach)g.live->view(g.live->user,-2,false,f.tick,f.targetNs);
            if(base && f.deferred){
                f.replay(g,1.f);
                f.deferred=false;
            }
            f.finishWindow(g);
        });
    }
    std::string report()const{
        return "\npipe sent="+std::to_string(sent)+" overlap="+std::to_string(overlap)+
            " blocked="+std::to_string(blocked)+" waitUs="+std::to_string(waitUs)+
            " fences="+std::to_string(fences)+timing;
    }
};
