// Standalone EGL pbuffer. Generated patterns, optionally followed by a captured frame.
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
#include <algorithm>
#include <unordered_map>
#include <string_view>
#include "../postfx/capture.h"
#include "sampler.h"
constexpr int W=320,H=180;
using Pixels=std::vector<uint32_t>;
Pixels read(const char* tag,int count=W*H){
    auto f=std::fopen((std::string("check-")+tag+".rgba").c_str(),"rb");
    ensure(f,"open image");Pixels p(count);
    ensure(std::fread(p.data(),4,p.size(),f)==p.size(),"read image");
    ensure(std::fgetc(f)==EOF,"unexpected image size");
    std::fclose(f);return p;
}
// The shader consumes only a binary depth test. Recreate its two classes
// from the desktop mask, then let the phone re-detect overlays from color.
void replay(){
    constexpr int width=1280,height=720,count=width*height;
    auto scene=read("input",count),base=read("final",count),mask=read("expected",count);
    auto reference=read("reference",count);
    Pixels z(count);
    for(int i=0;i<count;i++)z[i]=(mask[i]&0xff00)?0:0x80000000u;
    PostCapture p;p.w=width;p.h=height;p.bands[0]=.1f;p.bands[1]=.8f;p.bands[2]=.97f;
    GLuint src=0;glGenFramebuffers(1,&src);glBindFramebuffer(GL_FRAMEBUFFER,src);
    glActiveTexture(GL_TEXTURE0);
    auto col=p.tex(false);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,scene.data());
    auto dep=p.tex(true);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,width,height,0x84F9,0x84FA,z.data());
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,col,0);
    glFramebufferTexture2D(GL_FRAMEBUFFER,0x821A,GL_TEXTURE_2D,dep,0);
    ensure(!glGetError()&&glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"replay target");
    p.snapshot(src);ensure(p.captured,"replay snapshot");
    glBindTexture(GL_TEXTURE_2D,col);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,base.data());
    p.render();
    ensure(read("pass",count)==base&&read("mask",count)==mask,"replay input mismatch");
    auto aa=read("aa",count);
    int changed=0,protectedCount=0,different=0,maxError=0;
    long long error=0;
    for(int i=0;i<count;i++){
        if(mask[i]&65535){protectedCount++;ensure(aa[i]==base[i],"replay protection");}
        ensure((aa[i]>>24)==(base[i]>>24),"alpha");
        changed+=aa[i]!=base[i];different+=aa[i]!=reference[i];
        for(int shift:{0,8,16}){
            int delta=std::abs(int((aa[i]>>shift)&255)-int((reference[i]>>shift)&255));
            error+=delta;maxError=std::max(maxError,delta);
        }
    }
    printf("REPLAY AA=%d protected=%d protected_changes=0 vs_desktop_pixels=%d max_channel_error=%d mean_abs=%.7f\n",
        changed,protectedCount,different,maxError,double(error)/(3*count));
    ensure(changed>0&&protectedCount>0&&error<3LL*count/10,"unexpected AA divergence");
    glDeleteFramebuffers(1,&src);glDeleteTextures(1,&col);glDeleteTextures(1,&dep);
}
#include "motion.h"
int main(int argc,char** argv)try{
    auto display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    ensure(eglInitialize(display,nullptr,nullptr),"eglInitialize");
    const EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,16,EGL_STENCIL_SIZE,8,EGL_NONE};
    EGLConfig cfg{};EGLint n=0;
    ensure(eglChooseConfig(display,attrs,&cfg,1,&n)&&n,"config");
    const EGLint dims[]={EGL_WIDTH,W,EGL_HEIGHT,H,EGL_NONE};
    auto surface=eglCreatePbufferSurface(display,cfg,dims);
    const EGLint ver[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    auto ctx=eglCreateContext(display,cfg,EGL_NO_CONTEXT,ver);
    ensure(eglMakeCurrent(display,surface,surface,ctx),"makeCurrent");
    GLint z,s;glGetIntegerv(GL_DEPTH_BITS,&z);glGetIntegerv(GL_STENCIL_BITS,&s);
    printf("GPU=%s GL=%s depth=%d stencil=%d\n",glGetString(GL_RENDERER),glGetString(GL_VERSION),z,s);
    PostCapture p;p.w=W;p.h=H;p.bands[0]=.1f;p.bands[1]=.8f;p.bands[2]=.97f;
    setenv("RD_POST_DIR","check",1);
    GLuint src=0;
    glGenFramebuffers(1,&src);glBindFramebuffer(GL_FRAMEBUFFER,src);
    auto col=p.tex(false),dep=p.tex(true);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,col,0);
    glFramebufferTexture2D(GL_FRAMEBUFFER,0x821A,GL_TEXTURE_2D,dep,0);
    ensure(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"input FBO");

    setenv("RD_QUALITY_AF","1",1);
    QualitySampler q;q.start();
    ensure(q.cap>1,"AF unsupported on this device");
    auto vs=p.compile(GL_VERTEX_SHADER,R"(#version 300 es
    void main(){
        vec2 pos=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
        gl_Position=vec4(pos*2.-1.,0.,1.);
    })");
    auto fs=p.compile(GL_FRAGMENT_SHADER,R"(#version 300 es
    precision highp float;
    uniform highp sampler2D stripes;
    out vec4 outputColor;
    void main(){
        outputColor=texture(stripes,gl_FragCoord.xy*vec2(.42,6.7)/256.);
    })");
    auto prog=glCreateProgram();glAttachShader(prog,vs);glAttachShader(prog,fs);
    glLinkProgram(prog);GLint linked=0;glGetProgramiv(prog,GL_LINK_STATUS,&linked);
    ensure(linked,"stripe program");glUseProgram(prog);
    glUniform1i(glGetUniformLocation(prog,"stripes"),0);
    GLuint tex;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
    Pixels pattern(256*256);
    for(size_t i=0;i<pattern.size();i++)pattern[i]=i%8<4?0xffe6e6e6u:0xff141414u;
    uint32_t args[]={GL_TEXTURE_2D,0,GL_RGBA,256,256,0,GL_RGBA,GL_UNSIGNED_BYTE,1};
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,256,256,0,GL_RGBA,GL_UNSIGNED_BYTE,pattern.data());
    q.upload("glTexImage2D",args);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    q.begin();ensure(!q.armed,"missing mip chain");
    glGenerateMipmap(GL_TEXTURE_2D);q.upload("glGenerateMipmap",args);
    glViewport(0,0,W,H);glDisable(GL_DITHER);
    auto sample=[](){
        Pixels out(W*H);glDrawArrays(GL_TRIANGLES,0,3);
        glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,out.data());
        ensure(!glGetError(),"filter readback");return out;
    };
    auto base=sample();glActiveTexture(GL_TEXTURE1);q.begin();ensure(q.armed,"AF skipped");
    auto filtered=sample();q.end();auto restored=sample();
    GLint active=0;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    ensure(active==GL_TEXTURE1&&base==restored,"state or pixels leaked");glActiveTexture(GL_TEXTURE0);
    auto range=[](const Pixels& pixels){
        int lo=255,hi=0;
        for(auto v:pixels){int c=v&255;lo=std::min(lo,c);hi=std::max(hi,c);}
        return hi-lo;
    };
    printf("AF %.1fx stripe range before=%d during=%d after=%d\n",q.cap,range(base),range(filtered),range(restored));
    ensure(range(filtered)>range(base),"stripe contrast did not improve");
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_NEAREST);
    q.begin();ensure(q.armed,"mip filter skipped");q.end();
    // Verify independent paths, including a driver without AF support.
    const auto limit=q.cap;
    auto checkFilter=[&](bool af,bool tri,float cap){
        q.anisotropic=af;q.trilinear=tri;q.cap=cap;
        q.begin();
        GLfloat aniso=0;GLint minification=0;
        glGetTexParameterfv(GL_TEXTURE_2D,QualitySampler::AF,&aniso);
        glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&minification);
        ensure(aniso==(af?cap:1.f),"independent AF");
        ensure(minification==(tri?GL_LINEAR_MIPMAP_LINEAR:GL_LINEAR_MIPMAP_NEAREST),"independent trilinear");
        ensure(q.armed==(tri||(af&&cap>1.f)),"unexpected mutation");
        q.end();
        glGetTexParameterfv(GL_TEXTURE_2D,QualitySampler::AF,&aniso);
        glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&minification);
        ensure(aniso==1.f&&minification==GL_LINEAR_MIPMAP_NEAREST,"independent restore");
    };
    checkFilter(false,false,limit);
    checkFilter(true,false,limit);
    checkFilter(false,true,limit);
    checkFilter(true,true,1.f);
    checkFilter(true,true,limit);
    printf("FILTER independent toggles and simulated AF cap=1 passed, AF=%u tri=%u\n",q.afDraws,q.triDraws);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pattern.data());
    q.upload("glTexSubImage2D",args);q.begin();ensure(!q.armed,"mutable image");
    q.erase(&tex,1);ensure(q.images.empty(),"stale texture");q.report();
    glDeleteTextures(1,&tex);glUseProgram(0);glDeleteProgram(prog);glDeleteShader(vs);glDeleteShader(fs);
    glEnable(GL_SCISSOR_TEST);
    auto rect=[](int x,int y,int w,int h,float c,float d,bool writeZ){
        glScissor(x,y,w,h);glClearColor(c,c*.88f,c*.77f,1);glClearDepthf(d);
        glClear(GL_COLOR_BUFFER_BIT|(writeZ?GL_DEPTH_BUFFER_BIT:0));
    };
    rect(0,0,W,H,.13f,.79f,true);
    for(int y=0;y<H;y++)rect(60+y/2,y,W,1,.86f,.79f,true);
    rect(0,0,40,H,.36f,.05f,true);rect(260,0,60,H,.54f,.98f,true);
    p.snapshot(src);ensure(p.captured&&glIsEnabled(GL_SCISSOR_TEST),"depth or scissor");
    rect(0,70,W,28,.63f,0,false);
    Pixels before(W*H);
    glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,before.data());
    ensure(!glGetError(),"baseline");p.render();
    auto pass=read("pass"),aa=read("aa"),mask=read("mask");
    ensure(pass==before,"pass-through");
    int changed=0,protectedCount=0;
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        int i=y*W+x;
        bool hud=y>=70&&y<98,excluded=x<40||x>=260;
        ensure(((mask[i]&255)!=0)==hud&&(((mask[i]>>8)&255)!=0)==excluded,"protection mask");
        if(hud||excluded){protectedCount++;ensure(aa[i]==before[i],"protected area changed");}
        if(aa[i]!=before[i]){
            ensure(std::abs(x-(60+y/2))<=1,"changed unbroken region");
            changed++;
        }
    }
    ensure(changed>0,"empty AA");
    if(argc>1){
        if(!std::strcmp(argv[1],"motion"))motion();
        else if(!std::strcmp(argv[1],"replay"))replay();
        else ensure(false,"unknown test");
    }
    printf("PASS AF restored=%u, AA=%d, protected=%d unchanged, RGBA passthrough exact\n",q.restored,changed,protectedCount);
    eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroyContext(display,ctx);eglDestroySurface(display,surface);eglTerminate(display);
    return 0;
}catch(const std::exception& e){fprintf(stderr,"FAIL %s GL=%x\n",e.what(),glGetError());return 1;}
