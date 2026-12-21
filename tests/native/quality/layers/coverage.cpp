#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include <stdexcept>
#include "color_lut.h"
#include "../../angle-display.h"
void ensure(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
#include "../../postfx/capture.h"
#include "boundary.h"
#include "overlay-replay.h"

int main()try{
    constexpr int w=257,h=139;
    auto display=displayForTest();
    ensure(eglInitialize(display,nullptr,nullptr),"EGL display");
    const EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    EGLConfig cfg{};EGLint count=0;
    ensure(eglChooseConfig(display,attrs,&cfg,1,&count)&&count,"config");
    const EGLint dims[]={EGL_WIDTH,w,EGL_HEIGHT,h,EGL_NONE},ver[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    auto surface=eglCreatePbufferSurface(display,cfg,dims);
    auto ctx=eglCreateContext(display,cfg,EGL_NO_CONTEXT,ver);
    ensure(eglMakeCurrent(display,surface,surface,ctx),"context");
    std::printf("Renderer %s\n",glGetString(GL_RENDERER));
    std::string fragment;
    for(auto path:{"native/preview/color_layers.frag","native/preview/enhance.glsl"}){
        std::ifstream in(path);ensure(in.good(),path);
        fragment.append(std::istreambuf_iterator<char>(in),{});fragment+='\n';
    }
    // Patch only the in-memory test variant. An empty mask gives the
    // existing two-image behavior, including same-color ambiguities.
    fragment.insert(fragment.find("out vec4 result;"),"uniform highp sampler2D coverage;\nuniform bool inverseMask;\n");
    fragment.insert(fragment.find("    result.rgb=enhanced"),R"(
    if(textureSize(coverage,0)!=textureSize(finalColor,0))return;
    float mark=texelFetch(coverage,p,0).r;
    if(inverseMask?mark<1.:mark>0.)return;
)");
    PostCapture helper;
    auto program=glCreateProgram();
    glAttachShader(program,helper.compile(GL_VERTEX_SHADER,R"(#version 300 es
void main(){gl_Position=vec4(vec2((gl_VertexID<<1)&2,gl_VertexID&2)*2.-1.,0.,1.);})"));
    glAttachShader(program,helper.compile(GL_FRAGMENT_SHADER,fragment.c_str()));
    glLinkProgram(program);GLint linked=0;
    glGetProgramiv(program,GL_LINK_STATUS,&linked);ensure(linked,"layer link");
    glUseProgram(program);glDisable(GL_DITHER);
    glUniform4f(glGetUniformLocation(program,"tuning"),.80f,.72f,.37f,.42f);
    GLuint textures[5],out;
    glGenTextures(5,textures);glGenFramebuffers(1,&out);glBindFramebuffer(GL_FRAMEBUFFER,out);
    auto upload=[&](int slot,int w,int h,const void* data){
        glActiveTexture(GL_TEXTURE0+slot);glBindTexture(GL_TEXTURE_2D,textures[slot]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,data);
    };
    auto grade=color_lut::strips(color_lut::mildContrast());
    upload(2,256,32,grade.data());
    glUniform1i(glGetUniformLocation(program,"scene"),0);
    glUniform1i(glGetUniformLocation(program,"finalColor"),1);
    glUniform1i(glGetUniformLocation(program,"grade"),2);
    glUniform1i(glGetUniformLocation(program,"coverage"),4);
    // Use a known coverage map including invisible equal-color HUD strokes.
    using Pixels=std::vector<uint32_t>;
    Pixels scene(w*h),final(w*h),mask(w*h),clear(w*h);
    unsigned equal=0,visible=0;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        int i=y*w+x;
        scene[i]=final[i]=0xff000000u+0x010101u*(36+(x*5+y*3)%171);
        if(x%19<2){mask[i]=1;++equal;}
        else if(y%23==0){mask[i]=255;final[i]=0xffeeeeeeu;++visible;}
    }
    upload(0,w,h,scene.data());upload(1,w,h,final.data());upload(3,w,h,nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,textures[3],0);
    ensure(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"output");
    glViewport(0,0,w,h);
    layers::Probe probe;
    for(char op:std::string("CWWTUU"))probe.push(op);
    const layers::Surface now{1,2,3,w,h};
    layers::Evidence e{now,now,4,true,now};
    auto draw=[&](int flags,const Pixels& map,int width=w){
        if(!map.empty())upload(4,width,h,map.data());
        glUniform1i(glGetUniformLocation(program,"inverseMask"),map.empty());
        glUniform1i(glGetUniformLocation(program,"flags"),flags);
        glUniform1i(glGetUniformLocation(program,"layersReady"),layers::canComposite(probe,now,e));
        glDrawArrays(GL_TRIANGLES,0,3);
        Pixels result(w*h);
        glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,result.data());
        ensure(!glGetError(),"readback");
        return result;
    };
    for(int flags:{4,8,16,28}){
        auto reference=draw(flags,clear),protectedFrame=draw(flags,mask);
        unsigned leaks=0,changed=0;
        for(int i=0;i<w*h;i++){
            if(mask[i]){
                if(scene[i]!=final[i])ensure(reference[i]==final[i],"visible overlay leak");
                leaks+=reference[i]!=final[i];
                ensure(protectedFrame[i]==final[i],"coverage leak");
            }else{
                ensure(protectedFrame[i]==reference[i],"scene changed by mask");
                changed+=protectedFrame[i]!=final[i];
            }
        }
        ensure(changed>0&&leaks>0,"weak control case");
        std::printf("flags=%d equal=%u visible=%u colorOnlyLeaks=%u maskedLeaks=0 sceneChanged=%u\n",
                    flags,equal,visible,leaks,changed);
    }
    ensure(draw(0,mask)==final,"disabled");
    ensure(draw(28,mask,w-1)==final,"mask size");
    e.coverage->frame--;ensure(draw(28,mask)==final,"stale mask");
    e.coverage.reset();ensure(draw(28,mask)==final,"missing mask");
    e.coverage=now;e.hostConfirmedBoundary=false;ensure(draw(28,mask)==final,"untrusted cut");
    std::puts("PASS explicit coverage, equal-color overlay, disabled/missing/size/stale/unconfirmed bypass");
#include "replay-case.h"
    glDeleteFramebuffers(1,&out);glDeleteTextures(5,textures);glDeleteProgram(program);
    eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroyContext(display,ctx);eglDestroySurface(display,surface);eglTerminate(display);
}catch(const std::exception& e){std::fprintf(stderr,"FAIL %s\n",e.what());return 1;}
