#pragma once
// Headless check of the generic two-color-input path. CLI adds groups of
// width, height, clean RGBA file, composited RGBA file, all in GL row order.
static void checkColorLayers(int argc,char** argv){
    using Pixels=std::vector<uint32_t>;
    ensure((argc-1)%4==0,"expected width height scene.rgba final.rgba");
    std::string fragment;
    for(auto path:{"native/preview/color_layers.frag","native/preview/enhance.glsl"}){
        std::ifstream in(path);ensure(in.good(),path);
        fragment.append(std::istreambuf_iterator<char>(in),{});fragment+='\n';
    }
    PostCapture helper;
    auto program=glCreateProgram();
    glAttachShader(program,helper.compile(GL_VERTEX_SHADER,R"(#version 300 es
void main(){gl_Position=vec4(vec2((gl_VertexID<<1)&2,gl_VertexID&2)*2.-1.,0.,1.);})"));
    glAttachShader(program,helper.compile(GL_FRAGMENT_SHADER,fragment.c_str()));
    glLinkProgram(program);GLint linked=0;
    glGetProgramiv(program,GL_LINK_STATUS,&linked);ensure(linked,"layer link");
    glUseProgram(program);glDisable(GL_DITHER);
    glUniform4f(glGetUniformLocation(program,"tuning"),.80f,.72f,.37f,.42f);
    GLuint textures[4],out;
    glGenTextures(4,textures);glGenFramebuffers(1,&out);glBindFramebuffer(GL_FRAMEBUFFER,out);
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
    auto test=[&](int w,int h,const Pixels& clean,const Pixels& final,bool flat){
        upload(0,w,h,clean.data());upload(1,w,h,final.data());upload(3,w,h,nullptr);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,textures[3],0);
        ensure(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"layer target");
        glViewport(0,0,w,h);
        Pixels pixels(final.size());
        auto draw=[&](int flags,bool ready){
            glUniform1i(glGetUniformLocation(program,"flags"),flags);
            glUniform1i(glGetUniformLocation(program,"layersReady"),ready);
            glDrawArrays(GL_TRIANGLES,0,3);
            glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            ensure(!glGetError(),"layer draw");
        };
        int overlay=0,changed=0;
        for(int flags:{4,8,16,28}){
            draw(flags,true);
            for(size_t i=0;i<pixels.size();++i){
                ensure((pixels[i]>>24)==(final[i]>>24),"changed alpha");
                if(clean[i]!=final[i]){
                    ensure(pixels[i]==final[i],"changed overlay");
                    overlay+=flags==28;
                }
                if(flags==28)changed+=pixels[i]!=final[i];
            }
            if(flat&&flags==16)ensure(pixels==final,"UI emitted light");
        }
        ensure(overlay&&changed,"empty overlay or no effect");
        draw(0,true);ensure(pixels==final,"disabled mismatch");
        draw(28,false);ensure(pixels==final,"untrusted layers used");
        upload(0,1,1,clean.data());
        draw(28,true);ensure(pixels==final,"mismatched layers used");
        std::printf("PASS layers %dx%d overlay=%d changed=%d leaks=0 alpha=ok bypass=ok\n",w,h,overlay,changed);
    };
    // Portrait, odd dimensions, bright UI over a dark surface and alpha-only edges.
    Pixels clean(113*231,0x99303030),final=clean;
    for(int i=0;i<113*231;++i){
        if(i%113<20)final[i]=0xffffffff;
        if(i%113==21)final[i]=0xee303030;
    }
    test(113,231,clean,final,true);
    for(int j=1;j<argc;j+=4){
        int w=std::atoi(argv[j]),h=std::atoi(argv[j+1]);
        ensure(w>1&&h>1&&w<=4096&&h<=4096,"capture size");
        auto read=[&](const char* file){
            Pixels data(size_t(w)*h);std::ifstream in(file,std::ios::binary);
            ensure(in.read(reinterpret_cast<char*>(data.data()),data.size()*4)&&in.peek()==EOF,file);
            return data;
        };
        test(w,h,read(argv[j+2]),read(argv[j+3]),false);
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&out);glDeleteTextures(4,textures);
}
