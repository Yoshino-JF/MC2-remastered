#pragma once
// Desktop lab only. Re-issue an explicitly replayable, side-effect-free draw
// to a private color-only target. Leave all guest stencil bits untouched.
// Caller owns both surfaces, knows the dimensions, and must ensure a unified
// read/draw target, no queries, framebuffer fetch, feedback or storage writes.
struct OverlayReplay {
    // Alpha8 requires independent knowledge of the fragment output, not
    // merely the input texture format. Filtering can introduce smaller alpha.
    enum class Coverage { AllFragments, Alpha8, UnknownAlpha };
    GLuint origin,mask;
    bool valid=false;
    unsigned draws=0;
    static GLint get(GLenum key){GLint value;glGetIntegerv(key,&value);return value;}
    bool begin(bool trusted){
        valid=false;draws=0;
        if(!trusted||!mask||origin==mask||GLuint(get(GL_FRAMEBUFFER_BINDING))!=origin||
           get(GL_SAMPLES)||glIsEnabled(GL_STENCIL_TEST))return false;
        GLboolean channels[4];glGetBooleanv(GL_COLOR_WRITEMASK,channels);
        for(auto c:channels)if(!c)return false;
        GLfloat color[4];glGetFloatv(GL_COLOR_CLEAR_VALUE,color);
        bool clip=glIsEnabled(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_FRAMEBUFFER,mask);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE&&!get(GL_SAMPLES)){
            if(clip)glDisable(GL_SCISSOR_TEST);
            glClearColor(1,1,1,1);glClear(GL_COLOR_BUFFER_BIT);
            glClearColor(color[0],color[1],color[2],color[3]);
            if(clip)glEnable(GL_SCISSOR_TEST);
            valid=true;
        }
        glBindFramebuffer(GL_FRAMEBUFFER,origin);
        if(glGetError())valid=false;
        return valid;
    }
    template<class Draw> bool repeat(bool pure,Draw issue,Coverage mode=Coverage::AllFragments){
        if(!valid||!pure||GLuint(get(GL_FRAMEBUFFER_BINDING))!=origin||
           glIsEnabled(GL_DEPTH_TEST)||glIsEnabled(GL_STENCIL_TEST)||
           !glIsEnabled(GL_BLEND)||glIsEnabled(GL_SAMPLE_ALPHA_TO_COVERAGE)||
           glIsEnabled(GL_SAMPLE_COVERAGE)||get(GL_BLEND_EQUATION_RGB)!=GL_FUNC_ADD||
           get(GL_BLEND_EQUATION_ALPHA)!=GL_FUNC_ADD)return valid=false;
        GLboolean channels[4];glGetBooleanv(GL_COLOR_WRITEMASK,channels);
        for(auto c:channels)if(!c)return valid=false;
        GLint src=get(GL_BLEND_SRC_RGB),dst=get(GL_BLEND_DST_RGB);
        if(src!=get(GL_BLEND_SRC_ALPHA)||dst!=get(GL_BLEND_DST_ALPHA))return valid=false;
        if(mode==Coverage::UnknownAlpha)return valid=false;
        bool alpha=mode==Coverage::Alpha8;
        if(alpha&&(src!=GL_SRC_ALPHA||dst!=GL_ONE_MINUS_SRC_ALPHA||glIsEnabled(GL_DITHER)))
            return valid=false;
        glBindFramebuffer(GL_FRAMEBUFFER,mask);
        // Start white. Either mark every surviving fragment black or multiply
        // transmittance by (1 - source alpha), preserving zero-alpha holes.
        glBlendFunc(GL_ZERO,alpha?GL_ONE_MINUS_SRC_ALPHA:GL_ZERO);
        issue();
        glBlendFunc(src,dst);
        glBindFramebuffer(GL_FRAMEBUFFER,origin);
        if(glGetError())return valid=false;
        ++draws;
        return true;
    }
};
