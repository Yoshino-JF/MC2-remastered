#pragma once
// Experimental sampler. Eligibility depends on upload and sampling state only.
// No per-game hashes or model IDs. The cache holds descriptors, never pixel data.
#include "../../../native/preview/texture_inputs.h"
struct QualitySampler : TextureInputs {
    bool enable=std::getenv("RD_QUALITY_AF")!=nullptr;
    bool anisotropic=true,trilinear=true;
    bool changedAF=false,changedMin=false;
    unsigned afDraws=0,triDraws=0;
    GLfloat cap=1,original=1;
    GLint originalFilter=0,active=0,id=0;
    unsigned applied=0,restored=0,considered=0;
    bool armed=false,trace=true;
    void start(unsigned ceiling=8){
        cap=1.f;
        const auto* ext=reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
        if(ext&&extension(ext,"GL_EXT_texture_filter_anisotropic")){
            GLfloat maxValue=1;glGetFloatv(MAX_AF,&maxValue);
            cap=std::clamp(maxValue,1.f,float(std::clamp(ceiling,1u,8u)));
        }
        std::fprintf(stderr,"QUALITY enabled=%d cap=%.1f images=%zu\n",enable,cap,images.size());
    }
    void begin(){
        if(!enable||(!trilinear&&(!anisotropic||cap<=1.f)))return;
        considered++;
        glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);
        auto it=images.find(id);
        if(it!=images.end()){
            GLint mag=0;
            glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&originalFilter);
            glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,&mag);
            const auto& t=it->second;
            bool linear=originalFilter==GL_LINEAR_MIPMAP_NEAREST||originalFilter==GL_LINEAR_MIPMAP_LINEAR;
            bool safe=t.suitable()&&linear&&mag==GL_LINEAR;
            if(trace)std::fprintf(stderr,"QUALITY tex=%d %ux%u fmt=%x levels=%x generated=%d mutable=%d min=%x mag=%x safe=%d\n",
                id,t.w,t.h,t.format,t.levels,t.generated,t.dynamic,originalFilter,mag,safe);
            if(safe){
                changedAF=false;
                changedMin=trilinear&&originalFilter!=GL_LINEAR_MIPMAP_LINEAR;
                if(anisotropic&&cap>1.f){
                    glGetTexParameterfv(GL_TEXTURE_2D,AF,&original);
                    changedAF=original<cap;
                }
                if(changedAF||changedMin){
                    if(changedAF){glTexParameterf(GL_TEXTURE_2D,AF,cap);afDraws++;}
                    if(changedMin){glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);triDraws++;}
                    armed=true;applied++;
                }
            }
        }
        glActiveTexture(active);
    }
    void end(){
        if(!armed)return;
        glActiveTexture(GL_TEXTURE0);
        GLint current=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&current);
        ensure(current==id,"filter binding changed");
        if(changedAF)glTexParameterf(GL_TEXTURE_2D,AF,original);
        if(changedMin)glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,originalFilter);
        GLfloat actual=original;GLint returned=0;
        if(changedAF)glGetTexParameterfv(GL_TEXTURE_2D,AF,&actual);
        glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&returned);
        ensure(actual==original&&returned==originalFilter,"filter state leaked");
        glActiveTexture(active);armed=false;restored++;
    }
    void report()const{
        ensure(!armed&&applied==restored,"filter restore mismatch");
        std::fprintf(stderr,"QUALITY considered=%u applied=%u restored=%u\n",considered,applied,restored);
    }
};
