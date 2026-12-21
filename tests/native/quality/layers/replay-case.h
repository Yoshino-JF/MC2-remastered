// Included inside the host-owned offscreen test. No device or game assets.
{
    const auto previous=program;
    GLuint hud=glCreateProgram(),surfaces[2];
    glAttachShader(hud,helper.compile(GL_VERTEX_SHADER,R"(#version 300 es
void main(){gl_Position=vec4(vec2((gl_VertexID<<1)&2,gl_VertexID&2)*2.-1.,0.,1.);})"));
    glAttachShader(hud,helper.compile(GL_FRAGMENT_SHADER,R"(#version 300 es
precision highp float;
precision highp int;
uniform highp sampler2D background;
uniform int layer;
out vec4 rgba;
void main(){
    ivec2 p=ivec2(gl_FragCoord.xy);
    gl_FragDepth=layer==6?float(p.x+1)/float(textureSize(background,0).x+2):gl_FragCoord.z;
    if(layer==0){
        if(p.x%19>=2)discard;
        rgba=texelFetch(background,p,0);
    }else if(layer==1){
        if(p.y%23!=0)discard;
        rgba=vec4(.87,.61,.49,.5);
    }else if(layer==2){
        if(p.x%41!=9)discard;
        rgba=vec4(.1,.3,.8,0.);
    }else if(layer==3){
        // Full-screen layer. Transparent texels are deliberately not discarded.
        rgba=vec4(.9,.1,.2,0.);
        if(p.x%8==1)rgba=texelFetch(background,p,0);
        if(p.x%8==2)rgba.a=1./255.;
        if(p.x%8==3)rgba.a=128./255.;
    }else if(layer==4){
        rgba=vec4(.1,.4,.8,p.y%11==0?128./255.:0.);
    }else if(layer==6){
        rgba=texelFetch(background,p,0);
    }else{
        rgba=vec4(.9,.1,.2,1./1024.);
    }
})"));
    glLinkProgram(hud);glGetProgramiv(hud,GL_LINK_STATUS,&linked);ensure(linked,"link hud");
    glUseProgram(hud);glUniform1i(glGetUniformLocation(hud,"background"),0);
    glGenFramebuffers(2,surfaces);
    upload(1,w,h,scene.data());upload(4,w,h,nullptr);
    for(int i=1;i>=0;--i){
        glBindFramebuffer(GL_FRAMEBUFFER,surfaces[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,textures[i?4:1],0);
        ensure(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"replay target");
    }
    OverlayReplay replay{surfaces[0],surfaces[1]};
    auto read=[&]{
        Pixels data(w*h);
        glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
        ensure(!glGetError(),"overlay readback");
        return data;
    };
    auto issue=[](){glDrawArrays(GL_TRIANGLES,0,3);};
    auto state=[&]{
        ensure(GLuint(replay.get(GL_FRAMEBUFFER_BINDING))==surfaces[0]&&
               replay.get(GL_BLEND_SRC_RGB)==GL_SRC_ALPHA&&
               replay.get(GL_BLEND_DST_RGB)==GL_ONE_MINUS_SRC_ALPHA&&
               glIsEnabled(GL_SCISSOR_TEST)&&glIsEnabled(GL_BLEND),"guest state changed");
    };
    glEnable(GL_SCISSOR_TEST);
    glScissor(7,4,w-12,h-11);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glClearColor(.25f,.25f,.25f,.25f);
    ensure(!replay.begin(false),"untrusted boundary");
    ensure(replay.begin(true),"valid origin");
    glEnable(GL_STENCIL_TEST);
    ensure(!replay.repeat(true,issue)&&!replay.valid,"guest stencil");
    glDisable(GL_STENCIL_TEST);
    ensure(replay.begin(true),"reset stencil");
    glEnable(GL_DEPTH_TEST);
    ensure(!replay.repeat(true,issue),"late depth pass");
    glDisable(GL_DEPTH_TEST);
    ensure(replay.begin(true)&&!replay.repeat(false,issue),"unsafe shader");
    ensure(replay.begin(true),"reset shader");
    glBindFramebuffer(GL_FRAMEBUFFER,out);
    ensure(!replay.repeat(true,issue),"target change");
    glBindFramebuffer(GL_FRAMEBUFFER,surfaces[0]);
    state();ensure(read()==scene,"rejected draw touched source");
    auto renderHud=[&](bool copy){
        for(int layer=0;layer<3;++layer){
            glUniform1i(glGetUniformLocation(hud,"layer"),layer);
            issue();
            if(copy){
                ensure(!glGetError(),"guest draw failed");
                ensure(replay.repeat(true,issue),"replay rejected");
                state();
            }
        }
        return read();
    };
    const auto baseline=renderHud(false);
    upload(1,w,h,scene.data());
    ensure(replay.begin(true),"start mask");
    final=renderHud(true);
    ensure(replay.valid&&replay.draws==3&&final==baseline,"guest output drift");
    GLfloat saved[4];glGetFloatv(GL_COLOR_CLEAR_VALUE,saved);
    for(auto c:saved)ensure(c==.25f,"clear color drift");
    glBindFramebuffer(GL_FRAMEBUFFER,surfaces[1]);
    auto actual=read();
    unsigned hidden=0,visibleCount=0,outside=0,zeroAlpha=0;
    for(int i=0;i<w*h;++i){
        int x=i%w,y=i/w;
        bool inside=x>=7&&x<w-5&&y>=4&&y<h-7;
        bool protectedPixel=inside&&(x%19<2||y%23==0||x%41==9);
        ensure(actual[i]==(protectedPixel?0u:0xffffffffu),"wrong stencil-free mask");
        if(protectedPixel){
            if(final[i]==scene[i])++hidden;else ++visibleCount;
            zeroAlpha+=x%41==9&&x%19>=2&&y%23!=0;
        }else{++outside;ensure(final[i]==scene[i],"unmasked HUD");}
    }
    ensure(hidden&&visibleCount&&outside&&zeroAlpha,"weak fixture");
    glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER,out);glUseProgram(previous);
    // Reuse the actual on-GPU mask without re-uploading the CPU readback.
    probe={};
    for(char op:std::string("CWUUU"))probe.push(op);
    e={now,now,2,true,now};
    for(int flags:{4,8,16,28}){
        const auto result=draw(flags,Pixels{});
        unsigned changed=0;
        for(int i=0;i<w*h;++i){
            if(!actual[i])ensure(result[i]==final[i],"HUD changed");
            else changed+=result[i]!=final[i];
        }
        ensure(changed>0,"no scene enhancement");
        std::printf("flags=%d protected=%u equal=%u visible=%u zeroAlphaOnly=%u changed=%u leaks=0\n",
            flags,hidden+visibleCount,hidden,visibleCount,zeroAlpha,changed);
    }
    probe.push('W');
    ensure(draw(28,Pixels{})==final,"interleaved geometry");
    glBindFramebuffer(GL_FRAMEBUFFER,surfaces[0]);
    ensure(replay.begin(true),"clear mask on next frame");
    glBindFramebuffer(GL_FRAMEBUFFER,surfaces[1]);
    for(auto value:read())ensure(value==0xffffffffu,"stale mask");
    glBindFramebuffer(GL_FRAMEBUFFER,out);
#include "alpha-case.h"
#include "semantic-case.h"
    glDeleteProgram(hud);glDeleteFramebuffers(2,surfaces);
    std::puts("PASS host-only replay mask, baseline exact, reset, scissor, discard, stencil/depth/unsafe/target/interleaved bypass");
}
