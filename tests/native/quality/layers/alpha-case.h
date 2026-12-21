// Part of replay-case.h. Compare the same two full-screen layers under
// ordinary rendering, conservative coverage and alpha-aware coverage.
{
    using Mode=OverlayReplay::Coverage;
    const auto loc=glGetUniformLocation(hud,"layer");
    auto prepare=[&]{
        glBindFramebuffer(GL_FRAMEBUFFER,surfaces[0]);glUseProgram(hud);
        glDisable(GL_SCISSOR_TEST);glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        upload(1,w,h,scene.data());
        ensure(!glGetError(),"alpha fixture setup");
    };
    auto paint=[&](bool copy,Mode mode){
        prepare();
        if(copy)ensure(replay.begin(true),"alpha mask begin");
        for(int layer:{3,4}){
            glUniform1i(loc,layer);issue();
            ensure(!glGetError(),"full-screen overlay");
            if(copy)ensure(replay.repeat(true,issue,mode),"full-screen repeat");
            ensure(replay.get(GL_BLEND_SRC_RGB)==GL_SRC_ALPHA&&
                   replay.get(GL_BLEND_DST_RGB)==GL_ONE_MINUS_SRC_ALPHA&&
                   GLuint(replay.get(GL_FRAMEBUFFER_BINDING))==surfaces[0],"blend restore");
        }
        return read();
    };
    auto compose=[&](int flags){
        glDisable(GL_BLEND);glBindFramebuffer(GL_FRAMEBUFFER,out);glUseProgram(previous);
        probe={};
        for(char op:std::string("CWUU"))probe.push(op);
        e={now,now,2,true,std::nullopt};
        if(replay.valid&&replay.draws==2)e.coverage=now;
        return draw(flags,Pixels{});
    };
    final=paint(false,Mode::AllFragments);
    ensure(paint(true,Mode::AllFragments)==final,"binary baseline drift");
    glBindFramebuffer(GL_FRAMEBUFFER,surfaces[1]);
    for(auto value:read())ensure(value==0,"binary coverage did not saturate");
    ensure(compose(28)==final,"binary full-screen control");
    ensure(paint(true,Mode::Alpha8)==final,"alpha baseline drift");
    glBindFramebuffer(GL_FRAMEBUFFER,surfaces[1]);
    const auto alphaMap=read();
    unsigned holes=0,equalColor=0,faint=0,overlap=0;
    for(int i=0;i<w*h;++i){
        int x=(i%w)%8;
        bool second=(i/w)%11==0;
        unsigned value=alphaMap[i]&255u;
        if(!second&&x!=1&&x!=2&&x!=3){
            ++holes;
            ensure(alphaMap[i]==0xffffffffu&&scene[i]==final[i],"transparent area");
        }else{
            ensure(value<255,"coverage missed nonzero alpha");
            if(!second&&x==1){
                ++equalColor;
                ensure(!value&&scene[i]==final[i],"equal-color overlay");
            }
            if(!second&&x==2){++faint;ensure(value==254,"one-step alpha");}
            if(second&&x==3){++overlap;ensure(value>=62&&value<=64,"overlap transmission");}
        }
    }
    ensure(holes&&equalColor&&faint&&overlap,"alpha fixture");
    std::printf("fullscreen binaryBlocked=%d transparent=%u equal=%u alpha1=%u overlap=%u\n",
                w*h,holes,equalColor,faint,overlap);
    for(int flags:{4,8,16,28}){
        auto output=compose(flags);
        unsigned changed=0;
        for(int i=0;i<w*h;++i){
            if(alphaMap[i]!=0xffffffffu)ensure(output[i]==final[i],"alpha HUD leak");
            else changed+=output[i]!=final[i];
        }
        ensure(changed>0,"alpha mask hid all scene detail");
        std::printf("alpha flags=%d changed=%u leaks=0\n",flags,changed);
    }
    // Deliberate precision counterexample in the private target only. This
    // bypasses the alpha8 contract to measure rounding, never to authorize it.
    prepare();
    ensure(replay.begin(true),"fractional setup");
    glBindFramebuffer(GL_FRAMEBUFFER,surfaces[1]);
    glBlendFunc(GL_ZERO,GL_ONE_MINUS_SRC_ALPHA);glUniform1i(loc,5);
    for(int i=0;i<8;++i)issue();
    unsigned missed=0;
    for(auto value:read())missed+=(value&255u)==255u;
    std::printf("diagnostic alpha=1/1024 repeats=8 missed=%u/%d\n",missed,w*h);
    auto reject=[&](Mode mode,GLenum src,GLenum dst,bool dither){
        prepare();ensure(replay.begin(true),"reject setup");
        // A late unsupported draw must invalidate even a complete prior mask.
        for(int layer:{3,4}){
            glUniform1i(loc,layer);issue();
            ensure(replay.repeat(true,issue,Mode::Alpha8),"valid prefix");
        }
        glUniform1i(loc,5);glBlendFunc(src,dst);
        if(dither)glEnable(GL_DITHER);
        issue();auto untouched=read();
        ensure(!replay.repeat(true,issue,mode)&&!replay.valid,"unsafe mask accepted");
        ensure(GLuint(replay.get(GL_FRAMEBUFFER_BINDING))==surfaces[0]&&read()==untouched,"reject changed original");
        glDisable(GL_DITHER);
        ensure(compose(28)==untouched,"partial mask used");
    };
    reject(Mode::UnknownAlpha,GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,false);
    reject(Mode::Alpha8,GL_ONE,GL_ONE_MINUS_SRC_ALPHA,false);
    reject(Mode::Alpha8,GL_SRC_ALPHA,GL_ONE,false);
    reject(Mode::Alpha8,GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,true);
    std::puts("PASS fullscreen alpha8, overlap, exact output, unknown/premultiplied/additive/dither bypass");
}
