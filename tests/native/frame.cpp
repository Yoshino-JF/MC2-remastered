#include <cstdio>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <vector>
#include "../../native/preview/live.h"
#ifdef RD_HUD_PROBE
#include "../../native/preview/hud_controls.h"
#include "pad-step.h"
// Trace actual draws from the runtime, not the intended button schedule.
static void observeHud(void*,const HudControls& hud,uint32_t frame,uint64_t raw,uint64_t sent){
    const auto& layout=hud.layout;
    if(layout.preset==5 && (raw || frame%120==0))
        std::fprintf(stderr,"EDITOR %u hud=%d edit=%d selected=%d size=%d y=%d\n",frame,int(layout.visible),
            int(layout.editor.editing),layout.editor.selected,layout.editor.sizes[layout.editor.selected],layout.editor.barY);
    const unsigned stick=layout.stickArea.box[2]>layout.stickArea.box[0]?hud.stickParts:0;
    const unsigned state=stick*2+unsigned(layout.visible);
    static unsigned previous=~0u;
    if(state!=previous || raw || frame%120==0){
        std::fprintf(stderr,"PAD %u stick=%u fire=%u pressed=%u raw=%llx sent=%llx\n",
            frame,stick,unsigned(layout.visible),hud.firePressed,
            (unsigned long long)raw,(unsigned long long)sent);
        previous=state;
    }
}
#endif
#include <windows.h>
#include <thread>
#include <stdexcept>
#ifdef RD_DIRECT_TEST
#include <chrono>
#endif
#ifdef RD_WARM_TEST
#include "warm.h"
static void warmFrame(unsigned frame){
    static unsigned built=0,hits=0,slices=0;
    static bool finished=false;
    if(frame<2 || finished || !std::getenv("RD_WARM_TEST"))return;
    if(frame==2 && (rdwarm::slice(0)!=-1 || rdwarm::slice(751)!=-1 || rdwarm::active.cursor!=0))std::abort();
    const int r=rdwarm::slice(750);
    const unsigned count=(r&255)+((r>>8)&255);
    if(r<0 || count<1 || count>8)std::abort();
    ++slices;built+=r&255;hits+=(r>>8)&255;
    if(r&rdwarm::done){
        if(built+hits!=std::size(rdwarm::plan) || rdwarm::slice(750)!=rdwarm::done)std::abort();
        finished=true;
        std::fprintf(stderr,"WARM_SESSION end=%u built=%u hits=%u slices=%u\n",frame,built,hits,slices);
    }
}
#endif
struct Replay {
    uint32_t limit,tap;
    bool fast,campaign,resume;
    unsigned hz=0;
#if defined(RD_HUD_STUDY) || defined(RD_HUD_PROBE)
    unsigned lastGestureFrame=0;
    size_t gestureOffset=0;
#endif
};
static int resumeTest(void*){
    std::fprintf(stderr,"RESUME_TEST\n");
    return std::getenv("RD_PAUSE_EXIT")?0:1;
}
#ifdef RD_GLYPH_STUDY
unsigned glyphStudyFrame;
bool glyphTrial=false;
#endif
static int next(void* data,uint32_t frame,uint32_t* clock,uint64_t* event,uint32_t guard){
#ifdef RD_GLYPH_STUDY
    glyphStudyFrame=frame+1;
#endif
    static const bool pause=std::getenv("RD_PAUSE_TEST")!=nullptr;
    static unsigned lastPause=~0u;
    if(pause && frame!=lastPause && (frame==0 || frame==90 || frame==181 || frame==400 || frame==1000 || frame==1510 || frame==3967)){
        lastPause=frame;
        return 3;
    }
#ifdef RD_WARM_TEST
    warmFrame(frame);
#endif
    if(guard && std::getenv("RD_TRACE_DROP"))std::fprintf(stderr,"DROP_GUARD %u\n",frame);
    auto& replay=*static_cast<Replay*>(data);
    if(frame>=replay.limit)return 0;
#ifdef RD_DIRECT_TEST
    // CPU wall time between callbacks. The scripted clock never sleeps
    // for display pacing. This measures the host, not a phone's frame rate.
    using Clock=std::chrono::steady_clock;
    static auto last=Clock::now();
    auto now=Clock::now();
#ifdef RD_GLYPH_STUDY
    if(frame==1508)std::fprintf(stderr,"GLYPH_FRAME %u %lld\n",frame,
        (long long)std::chrono::duration_cast<std::chrono::nanoseconds>(now-last).count());
#endif
    if((replay.resume && frame>=4141 && frame<=4440) ||
       (!replay.resume && frame>=3301 && frame<=3480))
        std::fprintf(stderr,"DIRECT %u %lld\n",frame,(long long)std::chrono::duration_cast<std::chrono::nanoseconds>(now-last).count());
    last=now;
#endif
    // Use one 60 Hz script. Deliver each edge once, on the first eligible frame.
    if(replay.hz){
        *clock=uint64_t(frame)*1000/replay.hz;
        uint32_t tick=uint64_t(frame)*60/replay.hz;
        if(frame && uint64_t(frame-1)*60/replay.hz==tick)return 1;
        frame=tick;
    }else *clock=replay.fast?frame*1000/60:(frame+1)*33;
#if defined(RD_HUD_STUDY) || defined(RD_HUD_PROBE)
    // Scripted physical contacts, supplied independently of the renderer.
    // Keep normal navigation until the selected mission is loaded.
    const char* stream=std::getenv("RD_HUD_GESTURES");
#ifdef RD_HUD_PROBE
    // Opt in to inspecting the ambush before the first rocket is fired.
    // Existing step files and their scripted prefix still start stepping at 2510.
    static const unsigned firstStep=[]{
        const char* early=std::getenv("RD_PAD_EARLY");
        return early && std::string(early)=="1" ? 1510u : 2510u;
    }();
    if(const char* dir=std::getenv("RD_PAD_STEP");dir && frame>=firstStep){
        static PadStep step(firstStep);
        // next() replaces the gesture buffer at each step boundary, even
        // when the new string reuses the old allocation or contains no taps.
        if(frame==step.until)replay.gestureOffset=0;
        if(!step.next(dir,frame,replay.limit,stream)){
            if(!step.stopped){
                PadStep::failed=true;
                std::fprintf(stderr,"STEP failed at %u\n",frame);
            }
            return 0;
        }
    }
#endif
    // Resume releases the last menu tap at 1506. The convoy gunner can
    // already die by 2475. Allow a scripted prefix before normal step mode.
    if(stream && frame>=1510){
        // Both the environment route and each validated step are ordered.
        const char* routeStart=stream;
        if(frame>replay.lastGestureFrame)stream+=replay.gestureOffset;
        while(*stream){
            unsigned tick=0,slot=0,action=0,x=0,y=0;
            int used=0;
            if(std::sscanf(stream,"%u,%u,%u,%u,%u;%n",&tick,&slot,&action,&x,&y,&used)!=5 ||
               used<=0 || slot>1 || action<1 || action>3 || x>=800 || y>=480){
                std::fprintf(stderr,"invalid HUD gesture\n");
                return 0;
            }
            if(tick>frame)break;
            if(tick==frame)*event|=uint64_t((action<<20)|(x<<10)|y)<<(slot*32);
            stream+=used;
        }
        replay.gestureOffset=size_t(stream-routeStart);
        replay.lastGestureFrame=frame;
        return 1;
    }
#endif
    if(replay.campaign){
        auto tap=[&](uint32_t t,uint32_t x,uint32_t y){
            if(frame==t || frame==t+6)*event=((frame==t?2u:1u)<<20)|(x<<10)|y;
        };
        tap(replay.tap,400,240);
        if(replay.resume){
            tap(400,726,86); // Continue, not New game
            tap(replay.hz?1500:880,715,430);
            if(replay.hz){
#ifdef RD_HUD_STUDY
                // Independent edge probes after the oilrig intro. Use a fresh
                // profile, never combine these taps with the standard burst.
                if(const char* points=std::getenv("RD_HUD_POINTS");points && frame>=3960){
                    unsigned index=(frame-3960)/36, phase=(frame-3960)%36;
                    if(phase==0 || phase==8){
                        unsigned x=0,y=0;
                        for(unsigned i=0;i<=index;i++){
                            int used=0;
                            if(std::sscanf(points,"%u,%u;%n",&x,&y,&used)!=2 || used<=0 || x>=800 || y>=480){
                                std::fprintf(stderr,"invalid HUD probe %u\n",index);
                                return 0; // rejected by the required frame count
                            }
                            points+=used;
                        }
                        *event=((phase==0?2u:1u)<<20)|(x<<10)|y;
                    }
                    return 1;
                }
#endif
                // All tested rates have left the opening sequence at t=66s.
                if(frame==3960 || frame==4140)*event=((frame==3960?2u:1u)<<20)|(734u<<10)|395u;
#if defined(RD_TRACE_JIT) || defined(RD_WARM_TEST)
                // Unseen during profile training. Turn before triggering the same burst.
                static const bool alternate=std::getenv("RD_JIT_ALTERNATE")!=nullptr;
                if(alternate && frame>=3950 && frame<3960){
                    unsigned k=frame-3950;
                    *event=((k==0?2u:k==9?1u:3u)<<20)|((690u-19u*k)<<10)|208u;
                }
#endif
#if defined(RD_FIXED_DRAW) || defined(RD_LIVE_DRAW) || defined(RD_DIRECT_TEST)
                // Identical input for the control and interpolated replays.
                static const bool sweep=std::getenv("RD_LAB_SWEEP")!=nullptr;
                if(sweep){
                    tap(4170,772,454);
                    for(unsigned begin:{4200u,4250u,4300u,4350u}){
                        if(frame<begin || frame>begin+10)continue;
                        const unsigned k=frame-begin;
                        unsigned x=(begin/50)%2?420+31*k:730-31*k;
                        *event=((k==0?2u:k==10?1u:3u)<<20)|(x<<10)|212u;
                    }
#ifdef RD_DIRECT_TEST
                    // On 20:9 the old y=454 falls inside the fire hitbox.
                    // Aim at the center of the lower-right sight control.
                    tap(4380,772,462);
#else
                    tap(4380,772,454);
#endif
                }
#endif
            }
#ifdef RD_LIVE_DRAW
            // Keep fire on the second contact while the left thumb holds
            // forward. A stationary stick emits no additional move packets.
            if(frame>=3880 && frame<=4155 && std::getenv("RD_WALK_TEST")){
                *event<<=32;
                if(frame==3880 || frame==3882 || frame==4155)
                    *event|=uint64_t((frame==3880?2:frame==3882?3:1)<<20)|(140u<<10)|(frame==3880?340u:215u);
            }
#endif
            return replay.hz?1:2;
        }
        tap(400,692,121);
        tap(566,720,177);
        if(replay.hz){
            // Use a fixed start after the mission briefing finishes on all three rates.
            if(frame<1500)return 1;
            frame-=675;
        }
        tap(825,714,429);
        if(replay.hz)tap(1300,740,24);
        else for(unsigned t=940;t<=1460;t+=65)tap(t,740,24);
        // Both contacts start together, then move and lift independently.
        auto finger=[&](unsigned slot,unsigned action,unsigned x,unsigned y){
            *event|=uint64_t(((action+1)<<20)|(x<<10)|y)<<(32*slot);
        };
        if(frame==1500){finger(0,1,140,340);finger(1,1,630,220);}
        if(frame==1502){finger(0,2,140,280);finger(1,2,600,220);}
        if(frame==1510)finger(1,0,600,220);
        if(frame==1560)finger(1,1,640,215);
        if(frame==1600){finger(0,0,140,280);finger(1,2,655,215);}
        if(frame==1610)finger(1,0,655,215);
        if(replay.hz){
            if(frame>=1770 && frame<=1782){
                finger(0,frame==1770?1:frame==1782?0:2,640-40*(frame-1770),240);
            }
            return 1;
        }
        return 2;
    }
    if(frame==replay.tap || frame==replay.tap+3)
        *event=((frame==replay.tap?2u:1u)<<20)|(400u<<10)|240u;
    if(replay.fast && (frame==400 || frame==405))
        *event=((frame==400?2u:1u)<<20)|(705u<<10)|300u; // Options
    return 1;
}
#ifdef RD_LIVE_DRAW
// Exercise the actual window path against an EGL pbuffer without real-time sleeps.
static unsigned lastInput,views,mixedViews,windowViews,windowMixed;
static const auto logicThread=std::this_thread::get_id();
static bool pendingView;
static uint64_t lastTime;
static int liveNext(void* user,uint32_t frame,uint32_t* clock,uint64_t* event,uint32_t guard){
    if(std::this_thread::get_id()!=logicThread)std::abort();
    int r=next(user,frame,clock,event,guard);
    if(r!=1)return r;
    lastInput=frame+1;
    return std::getenv("RD_LIVE_SWITCH") && frame>=4200 && frame<4300?5:4;
}
static bool liveView(void*,int lead,bool mixed,uint32_t tick,int64_t){
    static const bool parallel=std::getenv("RD_PARALLEL")!=nullptr;
    if((std::this_thread::get_id()!=logicThread)!=parallel)std::abort();
    if(tick==30 && std::getenv("RD_PIPE_FAIL"))throw std::runtime_error("injected presentation error");
    if(lead>=0){
        uint64_t time=uint64_t(tick)*1000000000/60-lead;
        if(pendingView || time<=lastTime || time-lastTime<11111110 ||
           lead>11111112 || (lead!=0)!=mixed)std::abort();
        pendingView=true;
        lastTime=time;
    }else{
        if(!pendingView)std::abort();
        pendingView=false;
        ++views;mixedViews+=mixed;
        if(tick>=4141 && tick<=4440){++windowViews;windowMixed+=mixed;}
        if(std::getenv("RD_LIVE_SWITCH") && tick>4200 && tick<=4300 && mixed)std::abort();
    }
    return true;
}
#endif
std::vector<uint8_t> read(const char* path){
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if(!f || f.tellg()>320*1024*1024)std::exit(2);
    std::vector<uint8_t> bytes(f.tellg());f.seekg(0);
    if(!f.read(reinterpret_cast<char*>(bytes.data()),bytes.size()))std::exit(2);
    return bytes;
}
int main(int argc,char** argv){
    if(argc<5 || argc>7)return 2;
    auto lib=read(argv[1]),pack=read(argv[2]);
    char msg[1024]{};
    const char* requested=std::getenv("RD_TEST_SCALE");
    const int scale=argc>=6 && requested?std::atoi(requested):1;
    if(scale!=1 && scale!=2)return 2;
    int width=800*scale,height=480*scale;
    if(const char* size=std::getenv("RD_TEST_SIZE");size && *size && argc>=6){
        if(std::sscanf(size,"%dx%d",&width,&height)!=2 || !validSurface(width,height))return 2;
    }
    std::vector<uint32_t> pixels(width*height);
    Replay replay{unsigned(std::atoi(argv[3])),argc>=6?unsigned(std::atoi(argv[5])):0,argc==7,argc==7 && std::atoi(argv[6])>=2,argc==7 && std::atoi(argv[6])==4};
    HWND window=nullptr;
    if(auto hz=std::getenv("RD_RATE_TEST")){
        replay.hz=std::atoi(hz);
        if(!replay.campaign || (replay.hz!=60 && replay.hz!=90 && replay.hz!=100 && replay.hz!=120))return 2;
        replay.limit=uint64_t(replay.limit)*replay.hz/60;
    }
    if(argc==7 && (std::atoi(argv[6])&1)){
        window=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,width,height,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!window)return 4;
    }
    Live live{window,&replay,next};
#ifdef RD_HUD_PROBE
    const char* preset=std::getenv("RD_PAD_PRESET");
    if(!preset || *preset<'0' || *preset>'5' || preset[1] || replay.hz!=60)return 2;
    if(auto p=std::getenv("RD_BUTTON_SIZES"))live.buttonSizes=std::strtoull(p,nullptr,10);
    live.saveButtonSizes=[](void*,uint64_t n){std::fprintf(stderr,"HUD_SIZES %llu\n",(unsigned long long)n);};
    live.customControls=unsigned(*preset-'0');
    live.observeControls=observeHud;
#endif
#ifdef RD_LIVE_DRAW
    if(replay.hz!=60)return 2;
    if(!std::getenv("RD_LIVE_CONTROL")){
        live.next=liveNext;live.view=liveView;
        live.parallel=std::getenv("RD_PARALLEL")!=nullptr;
        live.auditEnd=replay.limit;
    }
#endif
    live.resume=resumeTest;
    live.width=width;live.height=height;
    live.textures=std::getenv("RD_TEXTURE_PACK");
    live.enhanceText=width>800 && !std::getenv("RD_ORIGINAL_TEXT");
    if(replay.campaign)live.profile=std::getenv("RD_TEST_PROFILE");
#ifdef RD_GLYPH_STUDY
    if(const char* prime=std::getenv("RD_GLYPH_PRIME")){
        // A private, throwaway profile trains the cache. Never touch the control slots.
        auto training=replay;
        training.resume=false; // train on the prison even for a subsequent oilrig load
        training.limit=1510;
        auto first=live;
        first.profile=prime;
        first.user=&training;
        if(render_session(lib.data(),lib.size(),pack.data(),pack.size(),0,pixels.data(),pixels.size(),msg,sizeof msg,&first))return 6;
        std::fprintf(stderr,"GLYPH_TRIAL\n");
        glyphTrial=true;
        std::fill(pixels.begin(),pixels.end(),0);
        msg[0]=0;
    }
#endif
    auto rc=render_session(lib.data(),lib.size(),pack.data(),pack.size(),argc>=6?0:replay.limit,pixels.data(),pixels.size(),msg,sizeof msg,argc>=6?&live:nullptr);
#ifdef RD_WARM_TEST
    if(rdwarm::slice(750)!=-1)std::abort(); // no stale CPU after teardown
#endif
    if(window)DestroyWindow(window);
#ifdef RD_HUD_PROBE
    if(PadStep::failed)return 7;
#endif
#ifdef RD_LIVE_DRAW
    std::fprintf(stderr,"LIVE ticks=%u views=%u mixed=%u sweep=%u sweepMixed=%u\n",lastInput,views,mixedViews,windowViews,windowMixed);
    if(live.view && !rc && (pendingView || lastInput!=replay.limit || views<=lastInput || !mixedViews))return 5;
#endif
    std::puts(msg);
    if(rc || window)return rc;
    std::ofstream output(argv[4],std::ios::binary);
    output.write(reinterpret_cast<const char*>(pixels.data()),pixels.size()*4);
    return output?0:3;
}
