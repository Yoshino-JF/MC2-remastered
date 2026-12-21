// No guest, depth texture, frame numbers, draw detection or MC2 depth ranges.
// A color input and an explicit exclusion mask are enough for this adapter.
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
#include "../angle-display.h"
void ensure(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
#include "../postfx/capture.h"
#include "color-layers-test.h"

int main(int argc,char** argv)try{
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
    std::ifstream file("native/preview/enhance.glsl");
    ensure(file.good(),"shader file");
    std::string fragment=R"(#version 300 es
precision highp float;
precision highp int;
uniform highp sampler2D scene;
uniform int flags;
out vec4 result;
ivec2 bound(ivec2 p){return clamp(p,ivec2(0),textureSize(scene,0)-1);}
vec3 color(ivec2 p){return texelFetch(scene,bound(p),0).rgb;}
bool skip(ivec2 p){return bound(p).x<32;}
)";
    fragment+=std::string(std::istreambuf_iterator<char>(file),{});
    fragment+=R"(
void main(){
    ivec2 p=ivec2(gl_FragCoord.xy);
    result=texelFetch(scene,p,0);
    if(!skip(p))result.rgb=enhanced(p,result.rgb,flags);
})";
    PostCapture compiler;
    auto prog=glCreateProgram();
    glAttachShader(prog,compiler.compile(GL_VERTEX_SHADER,R"(#version 300 es
void main(){gl_Position=vec4(vec2((gl_VertexID<<1)&2,gl_VertexID&2)*2.-1.,0.,1.);})"));
    glAttachShader(prog,compiler.compile(GL_FRAGMENT_SHADER,fragment.c_str()));
    glLinkProgram(prog);GLint ok=0;glGetProgramiv(prog,GL_LINK_STATUS,&ok);ensure(ok,"link");
    glUseProgram(prog);glDisable(GL_DITHER);
    glUniform4f(glGetUniformLocation(prog,"tuning"),.80f,.72f,.37f,.42f);
    std::vector<uint32_t> source(w*h),dest(w*h);
    for(int i=0;i<w*h;++i){
        int x=i%w,y=i/w;
        int v=x<32|| (x>=89&&x<100&&y>=45&&y<60)?255:32;
        if(x>130)v=40+(x>y+127?45:0)+(x%6==0?13:0);
        source[i]=0x99000000u+0x010101u*v;
    }
    auto bind=[&](int slot,const char* uniform,int width,int height,const void* pixels){
        GLuint tex;glGenTextures(1,&tex);glActiveTexture(GL_TEXTURE0+slot);glBindTexture(GL_TEXTURE_2D,tex);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
        glUniform1i(glGetUniformLocation(prog,uniform),slot);
    };
    bind(0,"scene",w,h,source.data());
    auto strips=color_lut::strips(color_lut::mildContrast());
    bind(1,"grade",256,32,strips.data());
    for(int pass:{0,4,8,16,28,32,64}){
        glUniform1i(glGetUniformLocation(prog,"flags"),pass);
        glDrawArrays(GL_TRIANGLES,0,3);
        glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,dest.data());
        ensure(glGetError()==GL_NO_ERROR,"readback");
        int changed=0;
        for(int i=0;i<w*h;++i){
            if(i%w<32)ensure(dest[i]==source[i],"protected pixel");
            ensure((dest[i]>>24)==0x99,"alpha");
            if(pass==64)for(int c=0;c<24;c+=8)
                ensure(std::abs(int((source[i]>>c)&255)-int((dest[i]>>c)&255))<=1,"identity LUT");
            changed+=dest[i]!=source[i];
        }
        if(pass!=64)ensure((pass==0)==(changed==0),"unexpected output");
        if(pass==16){
            ensure(dest[50*w+32]==source[50*w+32],"protected light leaked");
            ensure((dest[50*w+88]&255)>32,"missing bloom");
        }
        std::printf("flags=%d changed=%d\n",pass,changed);
    }
    std::puts("PASS depth-free input, neutral LUT, alpha, exclusions and highlight spread");
    checkColorLayers(argc,argv);
}catch(const std::exception& e){std::fprintf(stderr,"FAIL %s\n",e.what());return 1;}
