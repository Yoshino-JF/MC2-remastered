#pragma once
// Test-only GLES 3 consumer. Read from the current surface, never draw into it.
struct PostCapture {
    int w=0,h=0;
    GLuint fbo=0,color=0,depth=0,opaque=0;
    GLfloat bands[3]{};
    bool captured=false,unsupported=false,invalid=false;
    using Blit=void(GL_APIENTRY *)(GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLbitfield,GLenum);
    GLuint tex(bool z){
        GLuint id=0;glGenTextures(1,&id);glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,z?0x88F0:0x8058,w,h,0,z?0x84F9:GL_RGBA,z?0x84FA:GL_UNSIGNED_BYTE,nullptr);
        return id;
    }
    void markOpaque(){
        if(opaque||captured||unsupported)return;
        GLint previous=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
        opaque=tex(false);
        glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,w,h);
        glBindTexture(GL_TEXTURE_2D,previous);
        if(glGetError()!=GL_NO_ERROR)unsupported=true;
    }
    void snapshot(GLuint source=0){
        if(captured||unsupported)return;
        GLint z=0,s=0,samples=0;
        glGetIntegerv(GL_DEPTH_BITS,&z);glGetIntegerv(GL_STENCIL_BITS,&s);glGetIntegerv(GL_SAMPLES,&samples);
        auto blit=reinterpret_cast<Blit>(eglGetProcAddress("glBlitFramebuffer"));
        if(!std::strstr((const char*)glGetString(GL_VERSION),"OpenGL ES 3.")||!blit||z!=24||s!=8||samples){
            unsupported=true;return;
        }
        GLint previous=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
        GLboolean clip=glIsEnabled(GL_SCISSOR_TEST);
        if(clip)glDisable(GL_SCISSOR_TEST);
        glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        color=tex(false);depth=tex(true);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
        glFramebufferTexture2D(GL_FRAMEBUFFER,0x821A,GL_TEXTURE_2D,depth,0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE){
            glBindFramebuffer(0x8CA8,source); // READ_FRAMEBUFFER only
            blit(0,0,w,h,0,0,w,h,GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT,GL_NEAREST);
            captured=glGetError()==GL_NO_ERROR;
        }
        glBindFramebuffer(GL_FRAMEBUFFER,source);glBindTexture(GL_TEXTURE_2D,previous);
        if(clip)glEnable(GL_SCISSOR_TEST);
        if(!captured)unsupported=true;
    }
    GLuint compile(GLenum stage,const char* src){
        GLuint sh=glCreateShader(stage);glShaderSource(sh,1,&src,nullptr);glCompileShader(sh);
        GLint ok;glGetShaderiv(sh,GL_COMPILE_STATUS,&ok);
        if(!ok){char msg[2048]{};glGetShaderInfoLog(sh,sizeof msg,nullptr,msg);throw std::runtime_error(msg);}
        return sh;
    }
    void save(const char* tag){
        std::vector<uint8_t> rgba(w*h*4);
        glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
        ensure(!glGetError(),"post readback failed");
        auto name=std::string(std::getenv("RD_POST_DIR"))+"-"+tag+".rgba";
        auto fp=std::fopen(name.c_str(),"wb");ensure(fp,"output open");
        auto written=std::fwrite(rgba.data(),1,rgba.size(),fp);
        ensure(std::fclose(fp)==0&&written==rgba.size(),"output write");
    }
    // Invoke only after the original readback, at the end of a disposable session.
    void render(){
        if(!captured||invalid){
            std::fprintf(stderr,"POST bypass unsupported=%d invalid=%d\n",unsupported,invalid);return;
        }
        glActiveTexture(GL_TEXTURE0);
        GLuint finalColor=tex(false);
        glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,w,h);
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        if(opaque){
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,opaque,0);
            save("opaque");
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
        }
        save("scene");
        GLuint output=tex(false);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,output,0);
        glFramebufferTexture2D(GL_FRAMEBUFFER,0x821A,GL_TEXTURE_2D,0,0);
        ensure(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"post target");
        for(GLenum cap:{GL_BLEND,GL_CULL_FACE,GL_SCISSOR_TEST,GL_STENCIL_TEST,GL_DEPTH_TEST,GL_DITHER})glDisable(cap);
        glColorMask(1,1,1,1);glViewport(0,0,w,h);
        auto vs=compile(GL_VERTEX_SHADER,R"(#version 300 es
        void main(){
            vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
            gl_Position=vec4(p*2.0-1.0,0,1);
        })");
#ifdef RD_QUALITY
        auto f=std::fopen("tests/native/quality/edge.frag","rb");
#else
        auto f=std::fopen("tests/native/postfx/scene.frag","rb");
#endif
        ensure(f,"no fragment shader");
        std::vector<char> src(32769);auto count=std::fread(src.data(),1,32768,f);std::fclose(f);
        ensure(count&&count<32768,"shader length");
        auto fs=compile(GL_FRAGMENT_SHADER,src.data());
        auto p=glCreateProgram();glAttachShader(p,vs);glAttachShader(p,fs);glLinkProgram(p);
        GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);ensure(ok,"post link");
        glUseProgram(p);
        auto bind=[&](int i,const char* name,GLuint id){
            glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,id);
            glUniform1i(glGetUniformLocation(p,name),i);
        };
        bind(0,"finalColor",finalColor);bind(1,"scene",color);bind(2,"zbuf",depth);
        bind(3,"opaqueColor",opaque?opaque:color);
        glUniform3fv(glGetUniformLocation(p,"bands"),1,bands);
        int m=0;
#ifdef RD_QUALITY
        for(auto tag:{"pass","aa","mask"}){
#else
        for(auto tag:{"pass","depth","fx","mask","tone","cavity"}){
#endif
            glUniform1i(glGetUniformLocation(p,"mode"),m++);
            glDrawArrays(GL_TRIANGLES,0,3);save(tag);
        }
        std::fprintf(stderr,"POST captured %dx%d\n",w,h);
        glUseProgram(0);glDeleteProgram(p);glDeleteShader(vs);glDeleteShader(fs);
        GLuint ids[]={color,depth,finalColor,output,opaque};glDeleteTextures(5,ids);glDeleteFramebuffers(1,&fbo);
    }
};
