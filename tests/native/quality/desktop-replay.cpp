// ANGLE replay of captured phone inputs. The game, uploads and readback
// are outside timing. Reuse the phone compositor, including its context switch.
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "color_lut.h"
#include "../angle-display.h"
void ensure(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
#include "../postfx/capture.h"
#include "sampler.h"
struct PostStudy : PostCapture { GLuint screen=0; QualitySampler sampler; };
#define RD_EFFECTS
#include "sequence.h"

using Clock=std::chrono::steady_clock;
using Pixels=std::vector<uint32_t>;
constexpr int W=1280,H=720,N=W*H;
Pixels load(const std::string& name){
    Pixels p(N);
    std::ifstream file(name,std::ios::binary);
    if(!file.read(reinterpret_cast<char*>(p.data()),N*4)||file.peek()!=EOF)
        throw std::runtime_error("invalid capture "+name);
    return p;
}
struct Shot {
    GLuint source=0,finalColor=0;
    Pixels original,mask;
    void init(PostStudy& p,const std::string& prefix){
        original=load(prefix+"-pass.rgba");mask=load(prefix+"-mask.rgba");
        auto scene=load(prefix+"-scene.rgba"),depth=load(prefix+"-depth.rgba");
        for(auto& d:depth)d=(d<<24)|((d&0xff00)<<8)|((d>>8)&0xff00);
        auto upload=[&](bool z,const Pixels& a){
            GLuint id=p.tex(z);
            glTexSubImage2D(GL_TEXTURE_2D,0,0,0,W,H,z?0x84F9:GL_RGBA,z?0x84FA:GL_UNSIGNED_BYTE,a.data());
            ensure(!glGetError(),"capture upload");
            return id;
        };
        finalColor=upload(false,original);
        glGenFramebuffers(1,&source);glBindFramebuffer(GL_FRAMEBUFFER,source);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,upload(false,scene),0);
        glFramebufferTexture2D(GL_FRAMEBUFFER,0x821A,GL_TEXTURE_2D,upload(true,depth),0);
        ensure(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"source framebuffer");
    }
};
struct Task {
    const char* name;
    int pass; // -3 = drain only, -2 = copy, -1 = handoff round trip
    bool gpu;
    std::vector<double> us;
    void execute(SequenceAA& aa,const Shot& s)const{
        aa.gpuWait=gpu;
        aa.finalColor=s.finalColor;
        if(pass==-1){aa.handoff(aa.peer);aa.handoff(aa.game);}
        else if(pass>=-2){
            aa.copy(s.source);
            if(pass>=0)aa.draw(s.source,pass);
        }
        glFinish(); // same completion boundary in both variants
        ensure(!glGetError(),"end frame");
    }
    void report(){
        std::sort(us.begin(),us.end());
        size_t n=us.size();
        std::printf("%-10s %-6s %4zu %9.2f %9.2f\n",name,gpu?"fence":"finish",n,
            (us[(n-1)/2]+us[n/2])*.5,us[(95*n+99)/100-1]);
    }
};
Pixels read(SequenceAA& aa){
    Pixels p(N);
    glBindFramebuffer(GL_FRAMEBUFFER,aa.out);
    glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,p.data());
    ensure(!glGetError(),"readback");
    return p;
}
int main(int argc,char** argv)try{
    ensure(argc==3,"expected captures and shader");
    auto display=displayForTest();
    ensure(eglInitialize(display,nullptr,nullptr),"EGL display");
    const EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    EGLConfig cfg{};EGLint count=0;
    ensure(eglChooseConfig(display,attrs,&cfg,1,&count)&&count,"config");
    const EGLint dims[]={EGL_WIDTH,W,EGL_HEIGHT,H,EGL_NONE},ver[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    auto surface=eglCreatePbufferSurface(display,cfg,dims);
    auto ctx=eglCreateContext(display,cfg,EGL_NO_CONTEXT,ver);
    ensure(eglMakeCurrent(display,surface,surface,ctx),"context");
    std::printf("Renderer %s\n",glGetString(GL_RENDERER));
    PostStudy p;p.w=W;p.h=H;p.bands[0]=.1f;p.bands[1]=.8f;p.bands[2]=.97f;
    Shot shots[2];
    shots[0].init(p,std::string(argv[1])+"/oil");
    shots[1].init(p,std::string(argv[1])+"/prison");
    p.screen=shots[0].source;
    SequenceAA aa;
    aa.open(display,surface,ctx,cfg);
    aa.setup(p,shots[0].finalColor,argv[2]);
    ensure(aa.gpuWait,"missing fence mode");
    std::vector<Task> tasks={{"drain",-3,false},{"copy",-2,false}};
    for(auto [name,pass]:std::initializer_list<std::pair<const char*,int>>{
        {"switch",-1},{"pass",0},{"sharp",4},{"lut",8},{"bloom",16},{"combined",28},{"lite",32},{"full",1}})
        for(bool gpu:{false,true})tasks.push_back({name,pass,gpu});
    // Alternate inputs even within a pair, so that a stale texture cannot pass.
    for(int pass:{0,2,4,8,16,28,32,1,64}){
        Pixels baseline[2];
        for(int j=0;j<4;j++){
            int k=j%2;
            auto& s=shots[k];
            glBindFramebuffer(GL_FRAMEBUFFER,s.source);
            Task{"compare",pass,j>=2}.execute(aa,s);
            ensure(eglGetCurrentContext()==ctx,"context leaked");
            GLint fbo=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&fbo);
            ensure(GLuint(fbo)==s.source,"framebuffer leaked");
            auto a=read(aa);
            if(j<2)baseline[k]=a;
            else ensure(a==baseline[k],"fence changed output");
            if(pass==2){ensure(a==s.mask,"mask differs from phone");continue;}
            if(!pass)ensure(a==s.original,"pass-through");
            unsigned changed=0;
            for(int i=0;i<N;++i){
                if(s.mask[i]&65535)ensure(a[i]==s.original[i],"protected pixel");
                ensure((a[i]>>24)==(s.original[i]>>24),"alpha");
                if(pass==64)for(int c=0;c<24;c+=8)
                    ensure(std::abs(int((a[i]>>c)&255)-int((s.original[i]>>c)&255))<=1,"identity LUT");
                changed+=a[i]!=s.original[i];
            }
            if(pass&&pass!=64)ensure(changed,"empty pass");
        }
    }
    std::puts("PASS two phone scenes, 9 passes, masks, alpha, output equality and binding restoration");
    int samples=std::getenv("RD_WARP")?8:120;
    unsigned before=aa.transfers;
    for(int r=-8;r<samples;++r){
        for(size_t j=0;j<tasks.size();j++){
            // Rotate order to spread warm-up and frequency effects across passes.
            auto& t=tasks[(j+size_t(r+8)*5)%tasks.size()];
            auto& s=shots[(r+8)%2];
            glBindFramebuffer(GL_FRAMEBUFFER,s.source);
            auto start=Clock::now();
            t.execute(aa,s);
            double dt=std::chrono::duration<double,std::micro>(Clock::now()-start).count();
            if(r>=0)t.us.push_back(dt);
        }
    }
    ensure(aa.transfers-before==unsigned(samples+8)*16,"fence count mismatch");
    std::puts("stage      sync      N median_us    p95_us");
    for(auto& t:tasks)t.report();
    aa.release();
    eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroyContext(display,ctx);eglDestroySurface(display,surface);eglTerminate(display);
}catch(const std::exception& e){std::fprintf(stderr,"FAIL %s GL=%x\n",e.what(),glGetError());return 1;}
