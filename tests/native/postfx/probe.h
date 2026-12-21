#pragma once
#include "capture.h"
#ifdef RD_QUALITY
#include "../quality/sampler.h"
#endif
struct PostStudy : PostCapture {
#ifdef RD_QUALITY
    QualitySampler sampler;
#endif
    // MC2 profile. No shader IDs, mesh hashes, frame or draw numbers.
    PostStudy(){bands[0]=.1f;bands[1]=.8f;bands[2]=.97f;}
    bool world=false,farLayer=false;
    unsigned frame=1,draw=0;
    unsigned pick=std::getenv("RD_POST_FRAME")?std::atoi(std::getenv("RD_POST_FRAME")):0;
    void start(){
        if(frame!=pick)return;
#ifdef RD_QUALITY
        sampler.start();
#endif
        const char* ext=(const char*)glGetString(GL_EXTENSIONS);
        GLint z=0,s=0;glGetIntegerv(GL_DEPTH_BITS,&z);glGetIntegerv(GL_STENCIL_BITS,&s);
        std::fprintf(stderr,"POST gl=%s depth=%d stencil=%d\n",glGetString(GL_VERSION),z,s);
        for(const char* test:{"GL_ANGLE_depth_texture","GL_OES_depth_texture","GL_OES_packed_depth_stencil","GL_ANGLE_framebuffer_blit","GL_NV_read_depth","GL_ANGLE_read_depth","GL_NV_read_depth_stencil"})
            std::fprintf(stderr,"POST %s=%d\n",test,int(std::strstr(ext,test)!=nullptr));
    }
    void before(std::string_view fn,const uint32_t* a,GLuint fbo,int width,int height){
        if(frame!=pick)return;
        w=width;h=height;
        if(!fbo&&fn=="glClear"&&(a[0]&GL_DEPTH_BUFFER_BIT)){
            if(world&&farLayer&&!captured)snapshot();
            world=false;farLayer=false;
        }
        if(fn=="glClear"||fn=="glBindFramebuffer"){
            std::fprintf(stderr,"POST event=%s fbo=%u mask=%x dst=%u at=%u\n",fn=="glClear"?"clear":"bind",fbo,a[0],fn=="glClear"?0:a[1],draw);
        }
        if(fn!="glDrawElements"&&fn!="glDrawArrays")return;
        GLint prog=0,func=0;GLboolean write=0;GLfloat range[2]{};
        glGetIntegerv(GL_CURRENT_PROGRAM,&prog);glGetBooleanv(GL_DEPTH_WRITEMASK,&write);
        glGetIntegerv(GL_DEPTH_FUNC,&func);glGetFloatv(GL_DEPTH_RANGE,range);
        if(!fbo){
            bool tested=glIsEnabled(GL_DEPTH_TEST);
            if(tested&&write&&range[0]<.98f){
                if(captured||opaque)invalid=true;
                if(std::abs(range[0]-bands[0])<.0001f&&std::abs(range[1]-bands[1])<.0001f)world=true;
                if(std::abs(range[0]-bands[1])<.0001f&&std::abs(range[1]-bands[2])<.0001f)farLayer=true;
            }
            if(world&&farLayer&&tested&&!write&&glIsEnabled(GL_BLEND))markOpaque();
            if(world&&farLayer&&!tested&&glIsEnabled(GL_BLEND)&&range[0]>=.98f)snapshot();
#ifdef RD_QUALITY
            if(!captured&&tested&&write&&!glIsEnabled(GL_BLEND)&&range[0]>=bands[0]&&range[1]<=bands[2])
                sampler.begin();
#endif
        }
        std::fprintf(stderr,"POST draw %u %u %d %u %d%d%d %x %.4f %.4f\n",++draw,fbo,prog,fn=="glDrawElements"?a[1]:a[2],
            glIsEnabled(GL_DEPTH_TEST),write,glIsEnabled(GL_BLEND),func,range[0],range[1]);
    }
    void finish(unsigned next){frame=next;draw=0;if(frame==pick)start();}
};
