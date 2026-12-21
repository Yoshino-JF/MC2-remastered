#pragma once
#include "texture_proxy.h"

// Per-context opt-in. Never replace the guest's own objects or change their AF.
// The cache directory must be private to the app, with one active writer.
struct Economy {
    TextureInputs inputs;
    std::string path;
    std::unique_ptr<TextureProxy> proxy;
    bool active=false;
    void open(const char* directory,const char* pack){
        if(!directory||!*directory||(pack&&*pack)||proxy)return;
        try{
            namespace fs=std::filesystem;
            fs::path root(directory);
            if(!root.is_absolute())return;
            std::error_code ec;
            fs::create_directories(root,ec);
            if(ec||!fs::is_directory(root,ec))return;
            path=root.string();
            proxy=std::make_unique<TextureProxy>(path.c_str(),2048);
            proxy->maxPending=32u<<20;
            proxy->maxResident=64u<<20;
            proxy->worker.cache.limit=128u<<20;
            const auto* ext=reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
            if(ext&&TextureInputs::extension(ext,"GL_EXT_texture_filter_anisotropic")){
                GLfloat limit=1;glGetFloatv(TextureInputs::MAX_AF,&limit);
                if(limit>=2)proxy->af=2;
            }
            active=true;
        }catch(const std::exception&){active=false;}
    }
    void observe(const uint32_t* a,const uint8_t* data,unsigned stride,bool sub){
        if(!active||sub||a[0]!=GL_TEXTURE_2D||a[1])return;
        // A full redefinition invalidates even when the new image is ineligible.
        if(!a[3]||!a[4]||(a[3]&(a[3]-1))||(a[4]&(a[4]-1)))data=nullptr;
        proxy->observe(inputs,a,data,stride,sub);
    }
    void erase(const GLuint* ids,unsigned n){
        if(!active)return;
        for(unsigned i=0;i<n;++i)proxy->erase(ids[i]);
        inputs.erase(ids,n);
    }
    void before(std::string_view fn,const uint32_t* a,GLuint fbo){
        if(!active)return;
        if(fn!="glDrawElements"&&fn!="glDrawArrays"){
            try{
                inputs.upload(fn,a);
                proxy->invalidate(inputs,fn,a);
            }catch(const std::bad_alloc&){active=false;}
            return;
        }
        if(fbo||proxy->entries.empty()||a[0]!=GL_TRIANGLES||
           (fn=="glDrawElements"?a[1]:a[2])<=6||
           !glIsEnabled(GL_DEPTH_TEST)||glIsEnabled(GL_BLEND))return;
        GLboolean write=0;glGetBooleanv(GL_DEPTH_WRITEMASK,&write);
        GLint depth=0;glGetIntegerv(GL_DEPTH_FUNC,&depth);
        if(!write||(depth!=GL_LESS&&depth!=GL_LEQUAL))return;
        proxy->bind(inputs);
    }
    void end(){if(proxy)proxy->end();}
    void finish(){if(proxy)proxy->uploaded=false;}
    void release(bool report=false){
        if(!proxy)return;
        if(report)std::fprintf(stderr,"ECONOMY active=%d af=%.1f resident=%zu pending=%zu\n",
                               active,proxy->af,proxy->resident,proxy->pending);
        proxy->release(report);
        proxy.reset();inputs.images.clear();active=false;
    }
};
