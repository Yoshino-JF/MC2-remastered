// Exercise the actual replay's upload, invalidation and draw/restore paths.
// No game assets, device, cache files, or asynchronous CPU work are required.
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <unordered_map>
#include <stdexcept>
#include "texture_worker.h"
#include "../angle-display.h"
void ensure(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
#include "sampler.h"
struct PostStudy { QualitySampler sampler; GLfloat bands[3]={.1f,.8f,.97f}; };
#include "auto-texture.h"

using Bytes=texture_cache::Bytes;
using Clock=std::chrono::steady_clock;
using Chain=std::vector<Bytes>;
Bytes pattern(unsigned w,unsigned h,unsigned seed){
    Bytes data(size_t(w)*h*4);
    for(auto& b:data){seed=1664525u*seed+1013904223u;b=uint8_t(seed>>24);}
    return data;
}
GLint get(GLenum param){GLint v;glGetIntegerv(param,&v);return v;}
Chain readChain(GLuint id,unsigned w,unsigned h){
    GLint old=get(GL_FRAMEBUFFER_BINDING);
    GLuint fbo;glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
    Chain levels;
    for(int level=0;;level++){
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,id,level);
        ensure(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"missing mip level");
        levels.emplace_back(size_t(w)*h*4);
        glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,levels.back().data());
        ensure(!glGetError(),"mip readback");
        if(w==1&&h==1)break;
        w=std::max(1u,w/2);h=std::max(1u,h/2);
    }
    glBindFramebuffer(GL_FRAMEBUFFER,old);glDeleteFramebuffers(1,&fbo);
    return levels;
}
struct Fixture {
    AutoTexture tx;
    PostStudy post;
    GLuint original=0,other=0;
    const uint32_t draw[3]={GL_TRIANGLES,0,3};
    Fixture(){
        tx.dir="synthetic";
        glGenTextures(1,&original);glGenTextures(1,&other);
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,original);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glPixelStorei(GL_UNPACK_ALIGNMENT,8);
        glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glDepthRangef(.1f,.8f);
        glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,other);
        ensure(!glGetError(),"setup");
    }
    void seed(unsigned w,unsigned h,const Bytes& bytes,unsigned kib){
        tx.erase(original);tx.chunkKiB=kib;
        auto& e=tx.entries[original];
        e.params[0]=GL_LINEAR_MIPMAP_LINEAR;e.params[1]=GL_LINEAR;
        e.params[2]=e.params[3]=GL_REPEAT;
        e.job=std::make_shared<texture_cache::Worker::Job>();
        e.job->source.w=w/2;e.job->source.h=h/2;
        e.job->pixels=bytes;
        e.job->ready.store(true);
        e.resident=bytes.size()*3/2;tx.resident+=e.resident;
        post.sampler.images[original]={w/2,h/2,GL_RGBA,1,false,true};
    }
    void frame(){
        tx.finish();
        tx.priorWorld=true; // Simulate a preceding confirmed gameplay frame.
        tx.before(post,"glDrawArrays",draw,0);
    }
    void checkState(GLuint expected){
        ensure(get(GL_ACTIVE_TEXTURE)==GL_TEXTURE1&&GLuint(get(GL_TEXTURE_BINDING_2D))==other,"unit 1 leaked");
        glActiveTexture(GL_TEXTURE0);
        ensure(GLuint(get(GL_TEXTURE_BINDING_2D))==expected,"wrong draw binding");
        glActiveTexture(GL_TEXTURE1);
        ensure(get(GL_UNPACK_ALIGNMENT)==8&&!glGetError(),"unpack state leaked");
    }
    Chain verify(unsigned w,unsigned h,const Bytes& bytes,unsigned kib){
        seed(w,h,bytes,kib);
        unsigned rows=kib?std::max(1u,kib*1024/(w*4)):h;
        unsigned stripes=h>rows?(h+rows-1)/rows:0;
        unsigned first=tx.steps;
        for(unsigned i=0;i<=stripes;++i){
            frame();
            auto& e=tx.entries.at(original);
            ensure(tx.steps==first+i+1,"missed upload step");
            if(i<stripes){
                ensure(!e.proxy&&e.staging&&e.row==std::min(h,(i+1)*rows),"partial texture published");
                checkState(original);
                tx.end();
                tx.before(post,"glDrawArrays",draw,0);
                ensure(tx.steps==first+i+1,"two steps in one frame");
                checkState(original);
            }else{
                ensure(!e.job&&e.proxy&&!e.staging,"missing final proxy");
                checkState(e.proxy);
            }
            tx.end();checkState(original);
        }
        auto result=readChain(tx.entries.at(original).proxy,w,h);
        ensure(result[0]==bytes,"base level mismatch");
        tx.erase(original);ensure(!tx.resident,"budget leak");
        return result;
    }
    void invalidate(){
        constexpr unsigned w=514,h=638;
        auto a=pattern(w,h,7),b=pattern(w,h,13);
        auto reference=verify(w,h,b,0);
        ensure(verify(w,h,b,256)==reference,"three-row tail or mip mismatch");
        seed(w,h,a,256);
        glEnable(GL_BLEND);frame();tx.end();glDisable(GL_BLEND);
        ensure(!tx.entries.at(original).staging,"blended draw processed");
        frame();tx.end();
        auto partial=tx.entries.at(original).staging;
        ensure(partial,"missing partial texture");
        glActiveTexture(GL_TEXTURE0);
        uint32_t args[9]={GL_TEXTURE_2D};
        tx.before(post,"glTexSubImage2D",args,0);
        glActiveTexture(GL_TEXTURE1);
        ensure(!glIsTexture(partial)&&!tx.entries.count(original)&&!tx.resident,"partial not cancelled");
        post.sampler.erase(&original,1);
        // Re-observe the same guest GL name with different pixels.
        ensure(verify(w,h,b,256)==reference,"stale rows on name reuse");
        seed(w,h,a,256);frame();tx.end();
        partial=tx.entries.at(original).staging;
        tx.erase(original);
        ensure(!glIsTexture(partial)&&!tx.resident,"deleted source kept staging");
        seed(w,h,b,256);
        tx.entries.at(original).job->pixels.pop_back();
        frame();tx.end();checkState(original);
        ensure(tx.errors==1&&tx.entries.empty()&&!tx.resident,"malformed job not rejected");
        tx.errors=0;
        std::puts("PASS three-row tail, full mip chain, delayed publication, state restoration, blend bypass, invalidation, ID reuse, malformed data");
    }
};
struct Stats {
    unsigned kib;
    std::vector<double> peak,total,drained;
    unsigned frames=0;
    void trial(Fixture& f,unsigned w,const Bytes& bytes,bool measure){
        f.seed(w,w,bytes,kib);
        glFinish();
        double maxSubmit=0,sum=0,maxDrained=0;
        unsigned steps=0;
        do{
            auto start=Clock::now();
            f.frame();f.tx.end();
            auto submitted=Clock::now();
            glFinish();
            auto end=Clock::now();
            auto us=std::chrono::duration<double,std::micro>(submitted-start).count();
            sum+=us;maxSubmit=std::max(maxSubmit,us);
            maxDrained=std::max(maxDrained,std::chrono::duration<double,std::micro>(end-start).count());
            ensure(++steps<128&&!f.tx.errors&&f.tx.uploaded,"upload failed");
        }while(!f.tx.entries.at(f.original).proxy);
        f.checkState(f.original);
        f.tx.erase(f.original);
        if(measure){
            ensure(!frames||frames==steps,"variable step count");frames=steps;
            peak.push_back(maxSubmit);total.push_back(sum);drained.push_back(maxDrained);
        }
    }
    void report(unsigned w){
        for(auto* v:{&peak,&total,&drained})std::sort(v->begin(),v->end());
        auto mid=[](const auto& v){return (v[(v.size()-1)/2]+v[v.size()/2])/2;};
        std::printf("%4u %5u %2zu %5u %10.2f %10.2f %10.2f %10.2f %10.2f\n",w,kib,peak.size(),frames,
            mid(peak),peak[(95*peak.size()+99)/100-1],peak.back(),mid(total),mid(drained));
    }
};
int main()try{
    auto display=displayForTest();
    ensure(eglInitialize(display,nullptr,nullptr),"display");
    const EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    EGLConfig cfg{};EGLint count=0;
    ensure(eglChooseConfig(display,attrs,&cfg,1,&count)&&count,"config");
    const EGLint dims[]={EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE},ver[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    auto surface=eglCreatePbufferSurface(display,cfg,dims);
    auto ctx=eglCreateContext(display,cfg,EGL_NO_CONTEXT,ver);
    ensure(eglMakeCurrent(display,surface,surface,ctx),"context");
    std::printf("Renderer %s\n",glGetString(GL_RENDERER));
    Fixture f;f.invalidate();
    std::puts("side   KiB  n steps peakMed_us peakP95_us worst_us   totalMed_us drainPeakMed_us");
    bool software=std::getenv("RD_WARP")!=nullptr;
    for(unsigned side:{1024,2048}){
        auto bytes=pattern(side,side,57);
        auto baseline=f.verify(side,side,bytes,0);
        std::vector<Stats> options={{0},{512},{1024},{2048}};
        for(auto& opt:options)if(opt.kib)
            ensure(f.verify(side,side,bytes,opt.kib)==baseline,"mip chain regression");
        if(software)continue;
        for(unsigned round=0;round<36;++round)for(unsigned j=0;j<options.size();++j)
            options[(round+j)%options.size()].trial(f,side,bytes,round>=4);
        for(auto& opt:options)opt.report(side);
    }
    ensure(f.tx.draws==f.tx.restored&&f.tx.errors==0&&!f.tx.resident,"final state");
    std::puts("PASS 1024/2048 whole vs 512/1024/2048 KiB, identical RGBA at every mip, no binding leaks");
    glDeleteTextures(1,&f.original);glDeleteTextures(1,&f.other);
    eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroyContext(display,ctx);eglDestroySurface(display,surface);eglTerminate(display);
}catch(const std::exception& e){std::fprintf(stderr,"FAIL %s GL=%x\n",e.what(),glGetError());return 1;}
