// One render sequence, three possible meanings. Intent is external to the
// renderer. No intent field, asset names, or test labels enter the draw calls.
{
    GLuint zbuffer=0;
    glGenRenderbuffers(1,&zbuffer);
    glBindRenderbuffer(GL_RENDERBUFFER,zbuffer);
    glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT16,w,h);
    glBindFramebuffer(GL_FRAMEBUFFER,surfaces[0]);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,zbuffer);
    ensure(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"depth fixture");
    struct Observation {
        std::string events;
        Pixels opaque,first,last;
        bool operator==(const Observation&)const=default;
    };
    auto observe=[&]{
        Observation obs;
        glUseProgram(hud);
        glDisable(GL_SCISSOR_TEST);
        glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glDepthFunc(GL_LESS);
        glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        obs.events+='C';
        auto paint=[&](int layer){
            glUniform1i(glGetUniformLocation(hud,"layer"),layer);
            GLboolean write=0;glGetBooleanv(GL_DEPTH_WRITEMASK,&write);
            const bool tested=glIsEnabled(GL_DEPTH_TEST),blend=glIsEnabled(GL_BLEND);
            obs.events+=tested?(write&&!blend?'W':'T'):(blend?'U':'P');
            issue();return read();
        };
        glDisable(GL_BLEND);
        obs.opaque=paint(6); // Depth-tested backdrop with varying fragment depth.
        glDisable(GL_DEPTH_TEST);glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        obs.first=paint(0); // Equal-color stripes: decal or HUD.
        obs.last=paint(1);  // Translucent foreground.
        return obs;
    };
    const auto seen=observe();
    ensure(seen==observe()&&seen==observe(),"observable render sequence drift");
    ensure(seen.events=="CWUU"&&seen.opaque==scene&&seen.first==scene&&seen.last!=scene,
           "ambiguous fixture inputs");
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER,out);glUseProgram(previous);
    glDeleteRenderbuffers(1,&zbuffer);
    probe={};for(char op:seen.events)probe.push(op);
    ensure(probe.candidate()==2,"unexpected cut");
    final=seen.last;
    Pixels both(w*h),lastOnly(w*h);
    for(int i=0;i<w*h;++i){
        lastOnly[i]=(i/w)%23==0?255:0;
        both[i]=(i%w)%19<2?255:lastOnly[i];
    }
    // An oracle knows the semantic split. Compare the two desired composites
    // directly, independently of whether the state observer can authorize them.
    auto reference=[&](const Pixels& coverage){
        upload(4,w,h,coverage.data());
        glUniform1i(glGetUniformLocation(program,"inverseMask"),0);
        glUniform1i(glGetUniformLocation(program,"flags"),28);
        glUniform1i(glGetUniformLocation(program,"layersReady"),1);
        issue();return read();
    };
    const auto hudFirst=reference(both),hudLast=reference(lastOnly);
    unsigned menuConflict=0,splitConflict=0;
    for(int i=0;i<w*h;++i){
        if(both[i])ensure(hudFirst[i]==final[i],"HUD-first reference leak");
        if(lastOnly[i])ensure(hudLast[i]==final[i],"HUD-last reference leak");
        if(hudFirst[i]!=hudLast[i])ensure(both[i]&&!lastOnly[i],"nonlocal oracle drift");
        splitConflict+=hudFirst[i]!=hudLast[i];
        menuConflict+=hudFirst[i]!=final[i];
    }
    ensure(splitConflict&&menuConflict,"indistinguishable inputs need distinct outputs");
    e={now,now,2,false,now};
    ensure(draw(28,both)==final&&draw(28,lastOnly)==final,"unconfirmed overlay");
    e.hostConfirmedBoundary=true;
    ensure(draw(28,both)==hudFirst,"confirmed split");
    e.capturedAt=3;
    ensure(draw(28,lastOnly)==final,"host and candidate disagree");
    std::printf("PASS sameInputs=%s pixels=%d menuConflict=%u splitConflict=%u missing_or_disagree=original confirmed=exact\n",
                seen.events.c_str(),w*h,menuConflict,splitConflict);
}
