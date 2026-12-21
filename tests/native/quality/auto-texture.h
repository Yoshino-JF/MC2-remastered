#pragma once
#include "../../../native/preview/texture_proxy.h"
// Legacy depth-band experiment, confined to replay tests.
struct AutoTexture : TextureProxy {
    AutoTexture():TextureProxy(std::getenv("RD_TEXTURE_CACHE"),
        std::getenv("RD_UPLOAD_KIB")?std::atoi(std::getenv("RD_UPLOAD_KIB")):0){}
    // The menu also has opaque depth-writing geometry. Require a complete
    // gameplay depth split in the preceding frame, using the caller's profile.
    bool priorWorld=false,world=false,farLayer=false,complete=false,blocked=false;
    void finish(){
        uploaded=false;
        priorWorld=!blocked&&(complete||(world&&farLayer));
        world=farLayer=complete=blocked=false;
    }
    void before(PostStudy& post,std::string_view fn,const uint32_t* a,GLuint fbo){
        if(!enabled())return;
        auto& tracker=post.sampler;
        tracker.upload(fn,a);
        if(fbo||(fn=="glBindFramebuffer"&&a[1]))blocked=true;
        if(fn=="glClear"&&(a[0]&GL_DEPTH_BUFFER_BIT)){
            complete|=world&&farLayer;
            world=farLayer=false;
        }
        invalidate(tracker,fn,a);
        if(blocked||complete||(fn!="glDrawElements"&&fn!="glDrawArrays")||
           !glIsEnabled(GL_DEPTH_TEST)||glIsEnabled(GL_BLEND))return;
        GLboolean write=0;glGetBooleanv(GL_DEPTH_WRITEMASK,&write);
        if(!write)return;
        GLfloat range[2];glGetFloatv(GL_DEPTH_RANGE,range);
        auto band=[&](float lo,float hi){
            return std::abs(range[0]-lo)<.0001f&&std::abs(range[1]-hi)<.0001f;
        };
        bool primary=band(post.bands[0],post.bands[1]),distant=band(post.bands[1],post.bands[2]);
        world|=primary;farLayer|=distant;
        if(!priorWorld||entries.empty()||a[0]!=GL_TRIANGLES||
           !(primary||distant||band(0,post.bands[0])))return;
        bind(tracker);
    }
    void end(){
        auto prior=errors;
        TextureProxy::end();
        ensure(errors==prior,"automatic texture binding leaked");
    }
    void release(){TextureProxy::release(true);}
};
