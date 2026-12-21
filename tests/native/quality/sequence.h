#pragma once
// Test-only compositor for a private EGL context and single-sample D24S8.
// Output goes to a separate target. Never feed a postprocessed image into
// the next game frame. All GL objects live in the disposable test context.
struct SequenceAA {
    int passId=1;
    GLuint grade=0;
    GLuint finalColor=0,stage=0,program=0,scene=0,z=0,out=0;
    PostCapture::Blit blit=nullptr;
    int w=0,h=0;
    GLint mode=-1;
    EGLDisplay display=EGL_NO_DISPLAY;
    EGLSurface surface=EGL_NO_SURFACE;
    EGLContext game=EGL_NO_CONTEXT,peer=EGL_NO_CONTEXT;
    GLuint outputColor=0,peerTarget=0;
    using Fence=GLsync(GL_APIENTRY *)(GLenum,GLbitfield);
    using Wait=void(GL_APIENTRY *)(GLsync,GLbitfield,GLuint64);
    using Delete=void(GL_APIENTRY *)(GLsync);
    Fence fence=nullptr;
    Wait wait=nullptr;
    Delete destroy=nullptr;
    bool gpuWait=false;
    unsigned transfers=0;
    // Keep the two GL state machines isolated. Both directions need ordering:
    // the game owns the inputs and can read or overwrite them on return.
    void handoff(EGLContext next){
        GLsync ticket=nullptr;
        if(gpuWait){
            ticket=fence(0x9117,0); // GL_SYNC_GPU_COMMANDS_COMPLETE
            ensure(ticket!=nullptr,"shared frame fence");
            glFlush();
        }else glFinish();
        if(!eglMakeCurrent(display,surface,surface,next)){
            if(ticket)destroy(ticket);
            throw std::runtime_error("compositor context switch");
        }
        if(ticket){
            wait(ticket,0,~GLuint64(0)); // GL_TIMEOUT_IGNORED
            destroy(ticket);
            ensure(!glGetError(),"shared frame wait");
            ++transfers;
        }
    }
    void open(EGLDisplay d,EGLSurface s,EGLContext c,EGLConfig config){
        if(!std::getenv("RD_AA_ISOLATE"))return;
        display=d;surface=s;game=c;
        const EGLint attrs[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
        peer=eglCreateContext(d,config,c,attrs);
        ensure(peer!=EGL_NO_CONTEXT,"AA context");
    }
    void release(){
        if(peer!=EGL_NO_CONTEXT)eglDestroyContext(display,peer);
        peer=EGL_NO_CONTEXT;
    }
    void setup(PostStudy& p,GLuint src,const char* shaderPath="tests/native/quality/edge.frag"){
        finalColor=src;w=p.w;h=p.h;
        blit=reinterpret_cast<PostCapture::Blit>(eglGetProcAddress("glBlitFramebuffer"));
        ensure(blit&&std::strstr((const char*)glGetString(GL_VERSION),"OpenGL ES 3."),"sequence GLES 3");
        if(std::getenv("RD_POST_GPU_WAIT")){
            fence=reinterpret_cast<Fence>(eglGetProcAddress("glFenceSync"));
            wait=reinterpret_cast<Wait>(eglGetProcAddress("glWaitSync"));
            destroy=reinterpret_cast<Delete>(eglGetProcAddress("glDeleteSync"));
            ensure(peer!=EGL_NO_CONTEXT&&fence&&wait&&destroy,"GPU wait requires shared GLES 3 sync");
            gpuWait=true;
        }
        GLint previous=0,oldProg=0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);glGetIntegerv(GL_CURRENT_PROGRAM,&oldProg);
        auto make=[&](GLuint& f,GLuint color,GLuint depth){
            glGenFramebuffers(1,&f);glBindFramebuffer(GL_FRAMEBUFFER,f);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
            if(depth)glFramebufferTexture2D(GL_FRAMEBUFFER,0x821A,GL_TEXTURE_2D,depth,0);
            ensure(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"AA framebuffer");
        };
        scene=p.tex(false);z=p.tex(true);make(stage,scene,z);outputColor=p.tex(false);make(out,outputColor,0);
        glBindTexture(GL_TEXTURE_2D,previous);glBindFramebuffer(GL_FRAMEBUFFER,p.screen);
        auto vs=p.compile(GL_VERTEX_SHADER,R"(#version 300 es
        void main(){
            vec2 pt=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
            gl_Position=vec4(pt*2.-1.,0.,1.);
        })");
        auto file=std::fopen(shaderPath,"rb");ensure(file,"sequence shader");
        std::vector<char> code(32769);auto n=std::fread(code.data(),1,32768,file);std::fclose(file);
        ensure(n&&n<32768,"sequence shader length");
        auto fs=p.compile(GL_FRAGMENT_SHADER,code.data());
        program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);
        glLinkProgram(program);GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);ensure(ok,"sequence link");
        glDeleteShader(vs);glDeleteShader(fs);
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program,"finalColor"),0);
        glUniform1i(glGetUniformLocation(program,"scene"),1);
        glUniform1i(glGetUniformLocation(program,"zbuf"),2);
        glUniform3fv(glGetUniformLocation(program,"bands"),1,p.bands);
        mode=glGetUniformLocation(program,"mode");ensure(mode>=0,"sequence mode");
#ifdef RD_EFFECTS
        ensure(peer!=EGL_NO_CONTEXT,"effects need isolated context");
        if(auto select=std::getenv("RD_EFFECT_MASK"))passId=std::atoi(select);
        auto pixels=color_lut::strips(color_lut::mildContrast());
        glGenTextures(1,&grade);glBindTexture(GL_TEXTURE_2D,grade);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,256,32,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        glBindTexture(GL_TEXTURE_2D,previous);
        glUniform1i(glGetUniformLocation(program,"grade"),3);
        glUniform4f(glGetUniformLocation(program,"tuning"),.80f,.72f,.37f,.42f);
#endif
        glUseProgram(oldProg);ensure(!glGetError(),"sequence init");
    }
    void copy(GLuint src){
        bool clipped=glIsEnabled(GL_SCISSOR_TEST);
        if(clipped)glDisable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_FRAMEBUFFER,stage);
        glBindFramebuffer(0x8CA8,src);
        blit(0,0,w,h,0,0,w,h,GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT,GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER,src);
        if(clipped)glEnable(GL_SCISSOR_TEST);
        ensure(!glGetError(),"sequence copy");
    }
    void draw(GLuint src,int pass=1){
        if(peer!=EGL_NO_CONTEXT){
            // Diagnostic isolation. Synchronize shared texture access before
            // changing contexts. Framebuffer names belong to each context.
            handoff(peer);
            if(!peerTarget)glGenFramebuffers(1,&peerTarget);
            glBindFramebuffer(GL_FRAMEBUFFER,peerTarget);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,outputColor,0);
            bool complete=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
            glUseProgram(program);glUniform1i(mode,pass);
            glDisable(GL_DITHER);glViewport(0,0,w,h);
            glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,finalColor);
            glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,scene);
            glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,z);
            if(grade){glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,grade);}
            if(complete)glDrawArrays(GL_TRIANGLES,0,3);
            auto error=glGetError();
            handoff(game);
            ensure(complete&&!error,"AA isolated draw");
            return;
        }
        GLint prog=0,active=0,viewport[4],bindings[3];GLboolean mask[4];
        glGetIntegerv(GL_CURRENT_PROGRAM,&prog);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        glGetIntegerv(GL_VIEWPORT,viewport);glGetBooleanv(GL_COLOR_WRITEMASK,mask);
        const GLenum caps[]={GL_SCISSOR_TEST,GL_CULL_FACE,GL_DEPTH_TEST,GL_STENCIL_TEST,GL_BLEND,GL_DITHER};
        bool was[6]{};
        for(int i=0;i<6;i++){was[i]=glIsEnabled(caps[i]);if(was[i])glDisable(caps[i]);}
        GLuint textures[]={finalColor,scene,z};
        glBindFramebuffer(GL_FRAMEBUFFER,out);glUseProgram(program);glUniform1i(mode,pass);
        for(int i=0;i<3;i++){
            glActiveTexture(GL_TEXTURE0+i);glGetIntegerv(GL_TEXTURE_BINDING_2D,&bindings[i]);
            glBindTexture(GL_TEXTURE_2D,textures[i]);
        }
        glViewport(0,0,w,h);glColorMask(1,1,1,1);glDrawArrays(GL_TRIANGLES,0,3);
        for(int i=0;i<3;i++){glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,bindings[i]);}
        glActiveTexture(active);glUseProgram(prog);
        glColorMask(mask[0],mask[1],mask[2],mask[3]);glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
        for(int i=0;i<6;i++)if(was[i])glEnable(caps[i]);
        glBindFramebuffer(GL_FRAMEBUFFER,src);
        ensure(!glGetError(),"sequence compose");
    }
};

// Store the same top-of-frame strip per mode, after the timed draw. No
// readback, conversion, or writing is included in either adjacent sample.
struct StripCapture {
    static constexpr int width=960,height=240;
    std::vector<unsigned char> rgba,gray;
    std::FILE* file=nullptr;
    unsigned count=0;
    ~StripCapture(){if(file)std::fclose(file);}
    void start(){
        if(!std::getenv("RD_STRIPS"))return;
        file=std::fopen("check-strip.gray","wb");ensure(file,"open strip");
        gray.resize(width*height);rgba.resize(gray.size()*4);
    }
    void capture(unsigned frame,GLuint source,GLuint restore){
        if(!file)return;
        if((frame>=3880&&frame<=3919)||(frame>=3990&&frame<=4032)||(frame>=4283&&frame<=4375)){
            glBindFramebuffer(GL_FRAMEBUFFER,source);
            glReadPixels(160,480,width,height,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
            glBindFramebuffer(GL_FRAMEBUFFER,restore);ensure(!glGetError(),"strip read");
            for(int y=0;y<height;y++)for(int x=0;x<width;x++){
                auto* p=&rgba[4*((height-1-y)*width+x)];
                gray[y*width+x]=(77*p[0]+150*p[1]+29*p[2]+128)>>8;
            }
            ensure(std::fwrite(gray.data(),1,gray.size(),file)==gray.size(),"strip write");
            count++;
        }
        if(frame==4400){
            int rc=std::fclose(file);file=nullptr;ensure(rc==0&&count==176,"strip count");
            std::fprintf(stderr,"STRIPS %u %dx%d\n",count,width,height);
        }
    }
};

// Script window belongs to the benchmark, not to scene detection.
struct QualitySequence {
    using Clock=std::chrono::steady_clock;
    int mode=-1;
    bool copyOnly=false,drawOnly=false;
    unsigned frame=1,priorApplied=0;
    bool world=false,farLayer=false,cut=false,invalid=false,eligible=false,priorWorld=false;
    Clock::time_point start;
    SequenceAA aa;
    StripCapture strip;
    struct Row {unsigned frame,applied;bool scene,composed;long long ns;};
    std::vector<Row> rows;
    void setup(PostStudy& p,GLuint color){
        const char* value=std::getenv("RD_SEQUENCE");if(!value)return;
        mode=std::atoi(value);ensure(mode>=0&&mode<=3,"sequence mode");
        copyOnly=std::getenv("RD_COPY_ONLY");
        drawOnly=std::getenv("RD_DRAW_ONLY");
        p.sampler.trace=false;p.sampler.enable=mode&1;
        const char* limit=std::getenv("RD_AF_LIMIT");
        int ceiling=limit?std::atoi(limit):8;
        ensure(ceiling==1||ceiling==2||ceiling==4||ceiling==8,"invalid AF cap");
        p.sampler.start(unsigned(ceiling));
        strip.start();
        // Keep the guest-visible texture/program name sequence identical in
        // every mode. Reserve the same private resources even for the control.
        aa.setup(p,color);
        rows.reserve(800);
    }
    bool measuring()const{return frame>=3751&&frame<=4370;}
    void before(PostStudy& p,std::string_view fn,const uint32_t* a,GLuint target){
        if(mode<=0)return;
        if(mode&1)p.sampler.upload(fn,a);
        if(!measuring())return;
        if(target||(fn=="glBindFramebuffer"&&a[1])){invalid=true;return;}
        if(invalid)return;
        auto snapshot=[&](){
            if(world&&farLayer&&!cut){
                cut=true;
                if((mode&2)&&!drawOnly)aa.copy(p.screen);
            }
        };
        if(fn=="glClear"&&(a[0]&GL_DEPTH_BUFFER_BIT)){
            snapshot();world=false;farLayer=false;return;
        }
        if(fn!="glDrawArrays"&&fn!="glDrawElements")return;
        GLboolean write=0;GLfloat range[2];
        glGetBooleanv(GL_DEPTH_WRITEMASK,&write);glGetFloatv(GL_DEPTH_RANGE,range);
        bool tested=glIsEnabled(GL_DEPTH_TEST),blend=glIsEnabled(GL_BLEND);
        if(tested&&write&&range[0]<.98f){
            if(cut){invalid=true;return;}
            auto matches=[&](int i){return std::abs(range[0]-p.bands[i])<.0001f&&std::abs(range[1]-p.bands[i+1])<.0001f;};
            bool primary=matches(0),distant=matches(1);
            world|=primary;farLayer|=distant;
            // Require evidence from the previous frame before changing any draw.
            if((mode&1)&&priorWorld&&!blend&&(primary||distant))p.sampler.begin();
        }
        if(!tested&&blend&&range[0]>=.98f)snapshot();
    }
    void finish(PostStudy& p,unsigned done,GLuint target){
        if(mode<0)return;
        ensure(done==frame,"sequence frame drift");
        if(frame>=3750){
            eligible=cut&&!invalid&&!target;
            bool compose=eligible&&(mode&2)&&measuring()&&!copyOnly&&!drawOnly;
            if(compose)aa.draw(p.screen,aa.passId);
            if(drawOnly&&eligible&&measuring())aa.draw(p.screen,0);
            glFinish();
            auto end=Clock::now();
            unsigned delta=p.sampler.applied-priorApplied;
            if(frame>3750)rows.push_back({frame,delta,eligible,compose,
                std::chrono::duration_cast<std::chrono::nanoseconds>(end-start).count()});
            priorApplied=p.sampler.applied;
            strip.capture(frame,compose?aa.out:p.screen,p.screen);
            // Readbacks and diagnostic masks are outside both adjacent samples.
            if(frame==3900||frame==4020||frame==4210||frame==4260||frame==4309||frame==4359||frame==4400){
                ensure(!target,"unexpected final FBO");
                auto name=std::to_string(frame);
                glBindFramebuffer(GL_FRAMEBUFFER,compose?aa.out:p.screen);
                p.save(name.c_str());glBindFramebuffer(GL_FRAMEBUFFER,p.screen);
                if(compose){
                    p.save((name+"-source").c_str());
#ifdef RD_EFFECTS
                    if(aa.passId==28){
                        for(int flag:{4,8,16,64}){
                            aa.draw(p.screen,flag);glBindFramebuffer(GL_FRAMEBUFFER,aa.out);
                            p.save((name+"-"+std::to_string(flag)).c_str());
                            glBindFramebuffer(GL_FRAMEBUFFER,p.screen);
                        }
                    }
#endif
                    aa.draw(p.screen,2);glBindFramebuffer(GL_FRAMEBUFFER,aa.out);
                    p.save((name+"-mask").c_str());glBindFramebuffer(GL_FRAMEBUFFER,p.screen);
                }
            }
            if(frame==4400){
                if(aa.gpuWait)std::fprintf(stderr,"GPU_WAIT transfers=%u\n",aa.transfers);
                p.sampler.report();
                for(auto r:rows)std::fprintf(stderr,"SEQ %u %u %d %d %lld\n",r.frame,r.applied,r.scene,r.composed,r.ns);
                std::fprintf(stderr,"SUMMARY mode=%d samples=%zu af=%u tri=%u\n",mode,rows.size(),p.sampler.afDraws,p.sampler.triDraws);
            }
            priorWorld=eligible;world=farLayer=cut=invalid=false;
            start=Clock::now();
        }
        frame++;
    }
};
