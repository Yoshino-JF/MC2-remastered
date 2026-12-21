// Run with the private cache made by TextureTest. No guest assets required.
#include "../../native/preview/texture_pack.h"
#include <EGL/egl.h>
#include <cassert>
struct TexturePackProbe {
    static void load(TexturePack& pack,unsigned idx){
        assert(pack.slots[idx].side && pack.upload(pack.slots[idx]));
    }
};
static GLuint shader(GLenum kind,const char* src){
    GLuint s=glCreateShader(kind);
    glShaderSource(s,1,&src,nullptr);
    glCompileShader(s);
    GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);assert(ok);
    return s;
}
int main(int argc,char** argv){
    assert(argc==2);
    EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    assert(eglInitialize(d,nullptr,nullptr));
    EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,
                    EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    EGLConfig cfg;EGLint count;
    assert(eglChooseConfig(d,attrs,&cfg,1,&count) && count);
    EGLint dims[]={EGL_WIDTH,8,EGL_HEIGHT,8,EGL_NONE};
    auto surface=eglCreatePbufferSurface(d,cfg,dims);
    EGLint version[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    auto ctx=eglCreateContext(d,cfg,EGL_NO_CONTEXT,version);
    assert(eglMakeCurrent(d,surface,surface,ctx));
    TexturePack pack;pack.open(argv[1]);
    GLuint program=glCreateProgram();
    glAttachShader(program,shader(GL_VERTEX_SHADER,"attribute vec2 p; varying vec2 uv;void main(){uv=p*0.5+0.5;gl_Position=vec4(p,0.,1.);}"));
    glAttachShader(program,shader(GL_FRAGMENT_SHADER,"precision mediump float; varying vec2 uv;uniform sampler2D s;void main(){gl_FragColor=texture2D(s,uv);}"));
    glBindAttribLocation(program,0,"p");glLinkProgram(program);
    GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);assert(ok);glUseProgram(program);
    const GLfloat xyz[]={-1,-1,1,-1,-1,1,1,1};
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,xyz);glEnableVertexAttribArray(0);
    GLuint tex,fbo;glGenTextures(1,&tex);glGenFramebuffers(1,&fbo);
    glBindTexture(GL_TEXTURE_2D,tex);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    for(unsigned slot:{0u,1u}){
        TexturePackProbe::load(pack,slot);
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
        assert(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
        uint8_t rgba[4]{};
        glReadPixels(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
        assert(rgba[0]==0x66 && rgba[1]==0xcc && rgba[2]==0x99 && rgba[3]==0x40);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        for(int n:{1,4,8}){
            glViewport(0,0,n,n);glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);
            glDrawArrays(GL_TRIANGLE_STRIP,0,4);
            glReadPixels(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
            assert(glGetError()==GL_NO_ERROR && rgba[3]>=250);
            assert(slot?rgba[0]>rgba[2]+60:rgba[1]>rgba[0]+60);
        }
    }
    glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&tex);
    eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroyContext(d,ctx);eglDestroySurface(d,surface);eglTerminate(d);
    std::puts("PASS both cached atlases: exact straight RGBA, 1x1/4x4/8x8 minification");
}
