#pragma once
#include <chrono>

// Disposable EGL test. Time the synthetic draw and optional AA pass, then
// inspect a separate sequence so glReadPixels never enters the timings.
static void motion(){
    using Clock=std::chrono::steady_clock;
    constexpr int w=1280,h=720,frames=120;
    PostCapture p;p.w=w;p.h=h;
    QualitySampler q;q.trace=false;q.start();ensure(q.cap>1,"motion AF unsupported");
    glActiveTexture(GL_TEXTURE0);
    glViewport(0,0,w,h);
    GLuint colors[]={p.tex(false),p.tex(false)},targets[2];
    glGenFramebuffers(2,targets);
    for(int i=0;i<2;++i){
        glBindFramebuffer(GL_FRAMEBUFFER,targets[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colors[i],0);
        ensure(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"motion FBO");
    }
    GLuint depth=p.tex(true);
    Pixels z(w*h,0x80000000u);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,0x84F9,0x84FA,z.data());
    GLuint tex;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
    Pixels stripes(256*256);
    for(size_t i=0;i<stripes.size();i++)stripes[i]=(i%8<4)?0xffe6e6e6u:0xff141414u;
    uint32_t args[]={GL_TEXTURE_2D,0,GL_RGBA,256,256,0,GL_RGBA,GL_UNSIGNED_BYTE,1};
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,256,256,0,GL_RGBA,GL_UNSIGNED_BYTE,stripes.data());
    q.upload("glTexImage2D",args);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);q.upload("glGenerateMipmap",args);
    auto vs=p.compile(GL_VERTEX_SHADER,R"(#version 300 es
    void main(){
        vec2 v=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
        gl_Position=vec4(v*2.-1.,0.,1.);
    })");
    auto link=[&](const char* code){
        GLuint f=p.compile(GL_FRAGMENT_SHADER,code),prog=glCreateProgram();
        glAttachShader(prog,vs);glAttachShader(prog,f);glLinkProgram(prog);
        GLint ok=0;glGetProgramiv(prog,GL_LINK_STATUS,&ok);ensure(ok,"motion link");
        glDeleteShader(f);return prog;
    };
    auto world=link(R"(#version 300 es
    precision highp float;
    uniform highp sampler2D pattern;
    uniform int stepIndex;
    out vec4 frag;
    void main(){
        vec2 pt=gl_FragCoord.xy;
        float x=pt.x-float(stepIndex)*.25;
        float t=texture(pattern,vec2(x*.42,pt.y*6.7)/256.).r;
        float edge=step(720.+pt.y*.37,x);
        frag=vec4(vec3(pt.x<640.?t:edge),1.);
    })");
    auto input=std::fopen("tests/native/quality/edge.frag","rb");ensure(input,"motion shader");
    std::vector<char> code(32769);
    auto bytes=std::fread(code.data(),1,32768,input);std::fclose(input);
    ensure(bytes&&bytes<32768,"motion shader length");
    auto aa=link(code.data());
    glUseProgram(world);glUniform1i(glGetUniformLocation(world,"pattern"),0);
    auto step=glGetUniformLocation(world,"stepIndex");ensure(step>=0,"motion uniform");
    glUseProgram(aa);
    const GLfloat bands[]={.1f,.8f,.97f};
    glUniform3fv(glGetUniformLocation(aa,"bands"),1,bands);
    glUniform1i(glGetUniformLocation(aa,"mode"),1);
    glUniform1i(glGetUniformLocation(aa,"finalColor"),1);
    glUniform1i(glGetUniformLocation(aa,"scene"),1);
    glUniform1i(glGetUniformLocation(aa,"zbuf"),2);
    glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,colors[0]);
    glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,depth);
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,tex);
    auto draw=[&](int mode,int index){
        glBindFramebuffer(GL_FRAMEBUFFER,targets[0]);glUseProgram(world);glUniform1i(step,index);
        if(mode&1)q.begin();
        glDrawArrays(GL_TRIANGLES,0,3);
        if(mode&1)q.end();
        if(mode&2){
            glBindFramebuffer(GL_FRAMEBUFFER,targets[1]);glUseProgram(aa);
            glDrawArrays(GL_TRIANGLES,0,3);
        }
    };
    auto pixels=[&](int mode,int index){
        draw(mode,index);
        Pixels out(w*h);glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,out.data());
        ensure(!glGetError(),"motion read");return out;
    };
    auto original=pixels(0,0);
    std::vector<double> times[4];
    for(int i=0;i<48;i++)draw(i%4,i);
    glFinish();ensure(!glGetError(),"motion warmup");
    // Rotate order so no variant systematically runs first or last.
    for(int i=0;i<frames;i++)for(int j=0;j<4;j++){
        int mode=(i+j)%4;
        auto start=Clock::now();
        draw(mode,i);glFinish();
        double ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        times[mode].push_back(ms);
        ensure(!glGetError(),"motion draw");
    }
    const char* names[]={"base","af","aa","both"};
    int ranges[4]{};
    for(int mode=0;mode<4;mode++){
        auto& t=times[mode];std::sort(t.begin(),t.end());
        double prior[h]{},sum=0;int count=0;
        for(int i=0;i<=16;i++){
            auto out=pixels(mode,i);
            if(!i){
                int lo=255,hi=0;
                for(int x=16;x<600;x++){
                    int v=out[200*w+x]&255;lo=std::min(lo,v);hi=std::max(hi,v);
                }
                ranges[mode]=hi-lo;
                if(mode&2)ensure(out!=original,"motion AA inactive");
            }
            // Integrate lit coverage to estimate the edge position per row.
            for(int y=16;y<h-16;y++){
                int lit=0;
                for(int x=680;x<1100;x++)lit+=out[y*w+x]&255;
                double pos=1100.-lit/255.;
                ensure(std::abs(pos-(720.+(y+.5)*.37+.25*i))<1.5,"edge location");
                if(i){double delta=pos-prior[y]-.25;sum+=delta*delta;count++;}
                prior[y]=pos;
            }
        }
        printf("MOTION %s n=%d median_ms=%.5f p95_ms=%.5f stripe_range=%d edge_step_rmse_px=%.6f\n",
            names[mode],frames,(t[(frames-1)/2]+t[frames/2])*.5,t[(frames*95+99)/100-1],
            ranges[mode],std::sqrt(sum/count));
    }
    ensure(ranges[1]>ranges[0]&&ranges[3]>ranges[2],"motion filter inactive");
    ensure(pixels(0,0)==original,"motion restore pixels");
    q.report();ensure(q.applied==2*(frames+12+17),"motion draw count");
    printf("RESTORE exact=1 AF_draws=%u restored=%u\n",q.applied,q.restored);
    glUseProgram(0);glDeleteProgram(world);glDeleteProgram(aa);glDeleteShader(vs);
    glDeleteTextures(2,colors);glDeleteTextures(1,&tex);glDeleteTextures(1,&depth);
    glDeleteFramebuffers(2,targets);
}
