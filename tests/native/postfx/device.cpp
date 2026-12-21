// Standalone EGL pbuffer. Uses only generated rectangles, no runtime or game data.
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <stdexcept>
#include <cmath>
void ensure(bool test,const char* why){if(!test)throw std::runtime_error(why);}
#include "capture.h"
constexpr int W=320,H=180;
using Pixels=std::vector<uint32_t>;
Pixels read(const char* tag){
    auto f=std::fopen((std::string("check-")+tag+".rgba").c_str(),"rb");
    ensure(f,"open image");Pixels p(W*H);
    ensure(std::fread(p.data(),4,p.size(),f)==p.size(),"read image");
    std::fclose(f);return p;
}
int main()try{
    auto display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    ensure(eglInitialize(display,nullptr,nullptr),"eglInitialize");
    const EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,16,EGL_STENCIL_SIZE,8,EGL_NONE};
    EGLConfig cfg{};EGLint n=0;
    ensure(eglChooseConfig(display,attrs,&cfg,1,&n)&&n,"config");
    const EGLint dims[]={EGL_WIDTH,W,EGL_HEIGHT,H,EGL_NONE};
    auto surface=eglCreatePbufferSurface(display,cfg,dims);
    const EGLint ver[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    auto ctx=eglCreateContext(display,cfg,EGL_NO_CONTEXT,ver);
    ensure(eglMakeCurrent(display,surface,surface,ctx),"makeCurrent");
    GLint z,s;glGetIntegerv(GL_DEPTH_BITS,&z);glGetIntegerv(GL_STENCIL_BITS,&s);
    printf("GPU=%s GL=%s depth=%d stencil=%d\n",glGetString(GL_RENDERER),glGetString(GL_VERSION),z,s);
    PostCapture p;p.w=W;p.h=H;p.bands[0]=.1f;p.bands[1]=.8f;p.bands[2]=.97f;
    setenv("RD_POST_DIR","check",1);
    GLuint src=0;
#ifndef DEFAULT_SURFACE
    glGenFramebuffers(1,&src);glBindFramebuffer(GL_FRAMEBUFFER,src);
    auto col=p.tex(false),dep=p.tex(true);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,col,0);
    glFramebufferTexture2D(GL_FRAMEBUFFER,0x821A,GL_TEXTURE_2D,dep,0);
    ensure(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"input FBO");
#endif
    glEnable(GL_SCISSOR_TEST);
    auto rect=[](int x,int y,int w,int h,float c,float d,bool writeZ){
        glScissor(x,y,w,h);glClearColor(c,c*.88f,c*.77f,1);glClearDepthf(d);
        glClear(GL_COLOR_BUFFER_BIT|(writeZ?GL_DEPTH_BUFFER_BIT:0));
    };
    rect(0,0,W,H,.23f,.79f,true);
    rect(0,0,54,H,.32f,.05f,true);
    rect(96,0,44,H,.38f,.78925f,true);
    rect(210,0,58,H,.47f,.94f,true);
    rect(268,0,52,H,.27f,.98f,true);
    p.markOpaque();
    rect(0,40,W,26,.57f,0,false);
    p.snapshot(src);ensure(p.captured,"depth capture unsupported");
    ensure(glIsEnabled(GL_SCISSOR_TEST),"lost scissor");
    rect(0,118,W,24,.69f,0,false);
    Pixels before(W*H);
    glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,before.data());
    ensure(!glGetError(),"baseline");
    p.render();
    auto pass=read("pass"),fx=read("fx"),tone=read("tone"),depth=read("depth"),mask=read("mask");
    ensure(pass==before,"pass-through");
    int dark=0,diff=0,protectedCount=0,badDepth=0;
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        int i=y*W+x;
        bool hud=y>=118&&y<142,late=y>=40&&y<66;
        ensure(((mask[i]&255)!=0)==hud&&(((mask[i]>>16)&255)!=0)==late,"mask");
        if(hud||x<54||x>=268){
            protectedCount++;ensure(fx[i]==pass[i],"changed protected region");
        }
        if(late)ensure(fx[i]==tone[i],"darkened transparent region");
        uint32_t d=depth[i];
        float normalized=float(((d&255)<<16)|(d&65280)|((d>>16)&255))/16777215.f;
        float expected=x<54?.05f:x>=268?.98f:x>=210?.94f:x>=96&&x<140?.78925f:.79f;
        if(std::abs(normalized-expected)>=.000002f){
            if(!badDepth||(y==0&&(x==54||x==96||x==210||x==268)))
                printf("depth (%d,%d) expected=%.9f actual=%.9f raw=%08x\n",x,y,expected,normalized,d);
            badDepth++;
        }
        dark+=fx[i]!=tone[i];diff+=fx[i]!=pass[i];
    }
    printf("mismatch=%d, enhanced=%d, cavity=%d\n",badDepth,diff,dark);
    ensure(!badDepth,"depth value");
    ensure(diff&&dark,"empty effect");
    printf("PASS %d depth samples, %d protected unchanged, %d enhanced, %d cavity, RGBA passthrough exact\n",W*H,protectedCount,diff,dark);
    eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroyContext(display,ctx);eglDestroySurface(display,surface);eglTerminate(display);
    return 0;
}catch(const std::exception& e){fprintf(stderr,"FAIL %s GL=%x\n",e.what(),glGetError());return 1;}
