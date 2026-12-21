#pragma once
#include "texture_worker.h"
#include <string_view>
#include "texture_inputs.h"

// Own GPU names only for private copies. Call release before losing the context.
// The caller validates guest memory and decides which draws are eligible.
struct TextureProxy {
    using Source=texture_cache::Source;
    struct Entry {
        Source source;
        std::shared_ptr<texture_cache::Worker::Job> job;
        GLuint proxy=0,staging=0;
        unsigned row=0;
        GLint params[4]{};
        size_t resident=0;
    };
    std::unordered_map<GLuint,Entry> entries;
    const char* dir;
    texture_cache::Worker worker{dir};
    size_t pending=0,resident=0;
    unsigned rejected=0,limited=0,draws=0,restored=0,errors=0;
    using Clock=std::chrono::steady_clock;
    long long uploadUs=0,maxUploadUs=0,submitUs=0;
    unsigned deferred=0,uploads=0;
    unsigned chunkKiB;
    unsigned steps=0,stripes=0;
    long long maxMipUs=0;
    bool uploaded=false;
    GLfloat af=1;
    GLint previous=0,unit=0;
    size_t maxPending=96u<<20,maxResident=192u<<20;
    explicit TextureProxy(const char* path,unsigned kib):dir(path),chunkKiB(kib){}
    bool enabled()const{return dir&&*dir;}
    void erase(GLuint id){
        auto i=entries.find(id);
        if(i==entries.end())return;
        auto& e=i->second;
        pending-=e.source.rgba.size();
        resident-=e.resident;
        if(e.proxy)glDeleteTextures(1,&e.proxy);
        if(e.staging)glDeleteTextures(1,&e.staging);
        entries.erase(i);
    }
    void observe(TextureInputs& tracker,const uint32_t* a,const uint8_t* data,unsigned stride,bool sub){
        if(!enabled()||a[0]!=GL_TEXTURE_2D||a[1]||sub)return;
        GLint key=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&key);
        if(!key)return;
        erase(key);
        auto it=tracker.images.find(key);
        if(it==tracker.images.end()||it->second.dynamic||!data||a[5]||a[2]!=a[6]||
           (a[6]!=GL_RGBA&&a[6]!=GL_RGB)||a[7]!=GL_UNSIGNED_BYTE)return;
        if(pending+size_t(a[3])*a[4]*4>maxPending){++limited;return;}
        try{
            Source src;
            if(!src.copy(data,a[3],a[4],stride,a[6]==GL_RGBA?4:3)){++rejected;return;}
            auto& e=entries[key];
            e.source=std::move(src);
            pending+=e.source.rgba.size();
        }catch(const std::bad_alloc&){++errors;}
    }
    static constexpr GLenum keys[]={GL_TEXTURE_MIN_FILTER,GL_TEXTURE_MAG_FILTER,
                                    GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T};
    bool enqueue(Entry& e,const GLint* params){
        auto& src=e.source;
        size_t bytes=src.rgba.size()*4;
        // Bound the additional mipmapped GPU allocation independently from disk.
        size_t budget=bytes*3/2;
        GLint maxSide=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxSide);
        if(resident+budget>maxResident||2*int(std::max(src.w,src.h))>maxSide){++limited;return false;}
        auto start=Clock::now();
        pending-=src.rgba.size();
        Source owned=std::move(src);
        src.rgba.clear();
        std::copy_n(params,4,e.params);
        e.job=worker.submit(std::move(owned),params[2]==GL_REPEAT,params[3]==GL_REPEAT);
        if(!e.job){++limited;return false;}
        resident+=budget;e.resident=budget;
        submitUs+=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();
        return true;
    }
    // One submission per eligible frame across all entries. Only publish a
    // complete mip chain. Pending, changed or deleted sources stay on originals.
    bool upload(Entry& e){
        auto& src=e.job->source;
        auto& pixels=e.job->pixels;
        const unsigned w=2*src.w,h=2*src.h,stride=w*4;
        if(!w||!h||pixels.size()!=size_t(stride)*h){++errors;return false;}
        const bool split=chunkKiB&&pixels.size()>size_t(chunkKiB)*1024;
        uploaded=true;
        auto start=Clock::now();
        if(!e.staging){
            glGenTextures(1,&e.staging);
            if(!e.staging){glGetError();++errors;return false;}
            glBindTexture(GL_TEXTURE_2D,e.staging);
            if(glGetError()!=GL_NO_ERROR){++errors;return false;}
            for(int j=0;j<4;j++)glTexParameteri(GL_TEXTURE_2D,keys[j],e.params[j]);
            if(af>1)glTexParameterf(GL_TEXTURE_2D,TextureInputs::AF,af);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,split?nullptr:pixels.data());
            if(glGetError()!=GL_NO_ERROR){++errors;return false;}
        }else{
            glBindTexture(GL_TEXTURE_2D,e.staging);
            if(glGetError()!=GL_NO_ERROR){++errors;return false;}
        }
        bool finishUpload=!split||e.row==h;
        if(!finishUpload){
            const unsigned rows=std::min(h-e.row,std::max(1u,chunkKiB*1024/stride));
            glTexSubImage2D(GL_TEXTURE_2D,0,0,e.row,w,rows,GL_RGBA,GL_UNSIGNED_BYTE,
                            pixels.data()+size_t(e.row)*stride);
            e.row+=rows;++stripes;
        }else glGenerateMipmap(GL_TEXTURE_2D);
        if(glGetError()!=GL_NO_ERROR){++errors;return false;}
        if(finishUpload){
            e.proxy=e.staging;e.staging=0;
            e.job.reset();++uploads;
        }
        ++steps;
        long long us=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();
        uploadUs+=us;maxUploadUs=std::max(maxUploadUs,us);
        if(split&&finishUpload)maxMipUs=std::max(maxMipUs,us);
        return true;
    }
    void invalidate(TextureInputs& tracker,std::string_view fn,const uint32_t* a){
        if(fn=="glFramebufferTexture2D"){erase(a[3]);return;}
        if(fn=="glTexSubImage2D"||fn=="glCopyTexImage2D"||fn=="glCopyTexSubImage2D"||
           (fn=="glTexImage2D"&&a[1])||fn=="glGenerateMipmap"){
            if(a[0]==GL_TEXTURE_2D){
                GLint id=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);
                auto it=entries.find(id);
                if(it!=entries.end() && (it->second.proxy || it->second.job || !tracker.images.count(id) || tracker.images.at(id).dynamic))erase(id);
            }
            return;
        }
    }
    void bind(TextureInputs& tracker){
        glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);glActiveTexture(GL_TEXTURE0);
        GLint id=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);
        auto it=entries.find(id);
        if(it!=entries.end() && tracker.images.count(id) && tracker.images.at(id).suitable()){
            auto& e=it->second;
            GLint params[4]{};
            for(int j=0;j<4;j++)glGetTexParameteriv(GL_TEXTURE_2D,keys[j],&params[j]);
            GLfloat existing=1;
            if(af>1)glGetTexParameterfv(GL_TEXTURE_2D,TextureInputs::AF,&existing);
            if(existing<=af && (params[0]==GL_LINEAR_MIPMAP_LINEAR||params[0]==GL_LINEAR_MIPMAP_NEAREST) &&
               params[1]==GL_LINEAR && (params[2]==GL_REPEAT||params[2]==GL_CLAMP_TO_EDGE) &&
               (params[3]==GL_REPEAT||params[3]==GL_CLAMP_TO_EDGE)){
                if(!e.proxy&&!e.job){
                    bool ok=false;
                    try{ok=enqueue(e,params);}catch(const std::exception&){++errors;}
                    if(!ok)erase(id);
                    else ++deferred;
                }else if(std::equal(params,params+4,e.params)){
                    if(e.proxy){glBindTexture(GL_TEXTURE_2D,e.proxy);previous=id;}
                    else if(uploaded||!e.job->ready.load(std::memory_order_acquire))++deferred;
                    else if(!upload(e)){glBindTexture(GL_TEXTURE_2D,id);erase(id);}
                    else if(e.proxy)previous=id;
                    else{glBindTexture(GL_TEXTURE_2D,id);++deferred;}
                }
            }
        }
        if(previous)++draws;
        glActiveTexture(unit);
    }
    void end(){
        if(!previous)return;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,previous);
        GLint actual=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&actual);
        if(actual!=previous)++errors;
        glActiveTexture(unit);previous=0;++restored;
    }
    void release(bool report=false){
        if(!enabled())return;
        worker.stop();
        const auto& cache=worker.cache;
        if(report)std::fprintf(stderr,"AUTOTEX hits=%u built=%u corrupt=%u writes=%u skipped=%u draws=%u restored=%u errors=%u rejected=%u limited=%u submitted=%u completed=%u uploads=%u deferred=%u workerUs=%lld submitUs=%lld uploadUs=%lld maxUploadUs=%lld chunkKiB=%u steps=%u stripes=%u maxMipUs=%lld\n",
            cache.hits,cache.built,cache.bad,cache.writes,cache.skipped,draws,restored,errors+worker.failed,rejected,limited,
            worker.submitted,worker.completed,uploads,deferred,worker.workUs,submitUs,uploadUs,maxUploadUs,
            chunkKiB,steps,stripes,maxMipUs);
        while(!entries.empty())erase(entries.begin()->first);
    }
};
