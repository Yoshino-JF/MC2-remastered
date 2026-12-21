// Short desktop-only A/B adapter. Keep the real game surface intact and
// composite to the existing independent peer target, never back into gameplay.
#include "court-probe.h"
#include "court-sequence.h"

struct CourtReplay {
    PostStudy p;
    QualitySequence q;
    bool enabled=std::getenv("RD_COURT_FX")!=nullptr;
    bool diagnostic=std::getenv("RD_COURT_PRIMARY")!=nullptr;
    unsigned primaryFrames=0,distantFrames=0;
    bool primary=false,distant=false;
    unsigned active=0;
    void init(EGLDisplay display,EGLSurface surface,EGLContext game,EGLConfig cfg,int w,int h){
        q.mode=enabled?2:0;
        p.w=w;p.h=h;
        if(!enabled)return;
        GLint saved;glGetIntegerv(GL_TEXTURE_BINDING_2D,&saved);
        q.aa.open(display,surface,game,cfg);
        GLuint color=p.tex(false);
        glBindTexture(GL_TEXTURE_2D,saved);
        q.aa.setup(p,color,std::getenv("RD_COURT_SHADER"));
    }
    void before(std::string_view name,const uint32_t* args,GLuint target){
        if(!enabled||!q.measuring())return;
        if(diagnostic&&q.world&&!q.cut&&!q.invalid&&!target&&name=="glClear"&&(args[0]&GL_DEPTH_BUFFER_BIT)){
            q.aa.copy(0);q.cut=true;
        }
        q.before(p,name,args,target);
        primary|=q.world;distant|=q.farLayer;
        // Diagnostic only. Evaluate the same shader at the first HUD boundary
        // when just the primary band is present. Never change the normal gate.
        if(diagnostic&&q.world&&!q.cut&&!q.invalid&&!target&&
            (name=="glDrawArrays"||name=="glDrawElements")&&
            !glIsEnabled(GL_DEPTH_TEST)&&glIsEnabled(GL_BLEND)){
            GLfloat range[2];glGetFloatv(GL_DEPTH_RANGE,range);
            if(range[0]>=.98f){q.aa.copy(0);q.cut=true;}
        }
    }
    void finish(unsigned n,GLuint fbo){
        ensure(q.frame==n,"desktop frame drift");
        primaryFrames+=primary;distantFrames+=distant;primary=distant=false;
        if(n>=1950){
            bool compose=enabled&&q.measuring()&&q.cut&&!q.invalid&&!fbo;
            if(compose){
                GLint previous;glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
                glBindTexture(GL_TEXTURE_2D,q.aa.finalColor);
                glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,p.w,p.h);
                glBindTexture(GL_TEXTURE_2D,previous);
                ensure(!glGetError(),"copy final color");
                q.aa.draw(0,28);++active;
            }
            glFinish();
            if(n>=1970&&n<=2029)
                std::fprintf(stderr,"COURT %u %d %lld\n",n,int(compose),
                    (long long)std::chrono::duration_cast<std::chrono::nanoseconds>(QualitySequence::Clock::now()-q.start).count());
            if(n==2030){
                ensure(!fbo,"end framebuffer");
                std::fprintf(stderr,"COURT_BANDS primary=%u distant=%u diagnostic=%d\n",primaryFrames,distantFrames,diagnostic);
                std::fprintf(stderr,"COURT_VIEW composed=%d cut=%d invalid=%d active=%u\n",compose,q.cut,q.invalid,active);
                p.save("source");
                if(compose){
                    glBindFramebuffer(GL_FRAMEBUFFER,q.aa.stage);p.save("scene");
                    glBindFramebuffer(GL_FRAMEBUFFER,q.aa.out);p.save("result");
                    glBindFramebuffer(GL_FRAMEBUFFER,0);q.aa.draw(0,2);
                    glBindFramebuffer(GL_FRAMEBUFFER,q.aa.out);p.save("mask");
                    glBindFramebuffer(GL_FRAMEBUFFER,0);
                }
            }
            q.start=QualitySequence::Clock::now();
        }
        q.world=q.farLayer=q.cut=q.invalid=false;++q.frame;
    }
};
