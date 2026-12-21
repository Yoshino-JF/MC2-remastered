// Small live GLES test. Synthetic texture names and programs only.
#include "../../native/preview/texture_pack.h"
#include "../../native/preview/hud_bindings.h"
#include <EGL/egl.h>
#include <cassert>

static GLint state(GLenum name){
    GLint value=-1;glGetIntegerv(name,&value);return value;
}
static GLuint compile(GLenum kind,const char* src){
    GLuint shader=glCreateShader(kind);
    glShaderSource(shader,1,&src,nullptr);glCompileShader(shader);
    GLint ok=0;glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);assert(ok);
    return shader;
}
int main(){
    auto d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    assert(eglInitialize(d,nullptr,nullptr));
    EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_NONE};
    EGLConfig cfg;EGLint count=0;
    assert(eglChooseConfig(d,attrs,&cfg,1,&count) && count);
    EGLint dims[]={EGL_WIDTH,8,EGL_HEIGHT,8,EGL_NONE};
    auto surface=eglCreatePbufferSurface(d,cfg,dims);
    EGLint version[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    auto ctx=eglCreateContext(d,cfg,EGL_NO_CONTEXT,version);
    assert(eglMakeCurrent(d,surface,surface,ctx));
    TexturePack pack;
    HudBindings h;
    GLuint ids[3]{};
    glGenTextures(3,ids);
    auto select=[&](unsigned unit){
        glActiveTexture(GL_TEXTURE0+unit);
        pack.setActive(GL_TEXTURE0+unit);
        assert(unsigned(state(GL_ACTIVE_TEXTURE))==pack.activeUnit());
    };
    auto bind=[&](unsigned unit,unsigned id){
        select(unit);glBindTexture(GL_TEXTURE_2D,id);pack.bind(GL_TEXTURE_2D,id);h.bind(unit,id);
        assert(unsigned(state(GL_TEXTURE_BINDING_2D))==h.bound(unit,pack.bound2DZero()));
    };
    bind(0,ids[0]);h.replace(ids[0],true);
    bind(2,ids[0]);h.replace(h.bound(2,pack.bound2DZero()),false);
    assert(!h.matches(pack.bound2DZero())); // a write on unit 2 also invalidates unit 0
    h.replace(ids[0],true);bind(2,ids[1]);
    // Emulate a transient replacement in beginDraw, then exercise the real restore.
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,ids[2]);glActiveTexture(GL_TEXTURE2);
    pack.endDraw();
    assert(state(GL_ACTIVE_TEXTURE)==GL_TEXTURE2 && unsigned(state(GL_TEXTURE_BINDING_2D))==ids[1]);
    select(0);assert(unsigned(state(GL_TEXTURE_BINDING_2D))==pack.bound2DZero());
    bind(2,ids[0]);glDeleteTextures(1,ids);pack.erase(ids[0]);h.erase(ids[0]);
    assert(!h.matches(ids[0]) && !h.bound(2,pack.bound2DZero()) && !state(GL_TEXTURE_BINDING_2D));
    select(0);assert(!pack.bound2DZero() && !state(GL_TEXTURE_BINDING_2D));
    bind(0,ids[1]);assert(!h.matches(pack.bound2DZero()));
    h.replace(0,true);assert(!h.matches(0));
    glDeleteTextures(2,ids+1);

    GLuint program=glCreateProgram();
    GLuint vs=compile(GL_VERTEX_SHADER,"attribute vec2 Vertex,TexCoord0;void main(){gl_Position=vec4(Vertex,TexCoord0);}");
    GLuint fs=compile(GL_FRAGMENT_SHADER,"precision mediump float;void main(){gl_FragColor=vec4(1.);}");
    glAttachShader(program,vs);glAttachShader(program,fs);
    int calls=0;
    auto lookup=[&](unsigned id,const char* name){++calls;return glGetAttribLocation(id,name);};
    for(int pos:{0,1}){
        h.invalidate(program);
        glBindAttribLocation(program,pos,"Vertex");glBindAttribLocation(program,1-pos,"TexCoord0");
        glLinkProgram(program);
        GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);assert(ok);
        glUseProgram(program);h.current=program;
        assert(unsigned(state(GL_CURRENT_PROGRAM))==h.current);
        h.note(program,"Vertex",glGetAttribLocation(program,"Vertex"));
        for(int i=0;i<100;++i){
            auto pair=h.resolve(lookup);
            assert(pair.vertex==pos && pair.uv==1-pos);
        }
        assert(calls==pos+1);
    }
    glDeleteProgram(program);h.invalidate(program);
    assert(h.locations.empty() && unsigned(state(GL_CURRENT_PROGRAM))==program);
    glUseProgram(0);h.current=0;
    assert(h.resolve(lookup).vertex==-1 && calls==2);
    glDeleteShader(vs);glDeleteShader(fs);assert(glGetError()==GL_NO_ERROR);
    assert(eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT));
    eglDestroyContext(d,ctx);eglDestroySurface(d,surface);eglTerminate(d);
    std::puts("PASS GLES binding aliases, unit 0 restore, delete, relink and cached attributes");
}
