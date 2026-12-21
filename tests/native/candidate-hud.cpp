// Fixed 60 Hz pbuffer replay. New prison in RAM, oil from read-only slots.
// Compare the actual packets at the guest boundary and final pixels in RAM.
#include "live.h"
#include "hud_controls.h"
#include "bench-input.h"
#include <cstdlib>
#include <string>

namespace {
#ifdef RD_HUD_OIL
constexpr bool oil=true;
#else
constexpr bool oil=false;
#endif
constexpr unsigned width=2436,height=1120,limit=oil?4040:3450;
struct Touch {unsigned frame,slot,action,x,y;};
constexpr Touch prisonEvents[]={{2720,0,2,33,452},{2726,0,1,33,452},
    {3320,0,2,140,340},{3325,0,3,140,215},{3335,1,2,798,211},
    {3340,1,3,690,250},{3345,1,3,610,310},{3350,1,1,610,310},
    {3360,0,3,196,263},{3380,0,1,196,263}};
constexpr Touch oilEvents[]={{3940,0,2,140,340},{3945,0,3,140,215},
    {3960,1,2,734,395},{3970,0,3,176,260},{3980,1,1,734,395},
    {4000,0,1,176,260},{4010,1,2,798,211},{4015,1,3,690,250},
    {4020,1,3,610,310},{4025,1,1,610,310}};
struct Run {
    bool custom=false,bad=false;
    unsigned frame=0,pause=0,resumes=0,mapped=0,events=0,stick=0,fire=0,atlas=0,hints=0,hashes=0;
    uint64_t expected=0;
    std::string status;
};
int step(void* data,uint32_t f,uint32_t* clock,uint64_t* packet,uint32_t){
    auto& r=*static_cast<Run*>(data);
    if(r.frame!=f){r.bad=true;return -1;}
    if(f==limit)return 0;
    if(r.custom && f==(oil?3967u:3337u) && !r.pause){++r.pause;return 3;}
    *clock=f*1000/60;
    *packet=r.expected=0;
    auto tap=[&](unsigned t,unsigned x,unsigned y){
        if(f==t || f==t+6)*packet=r.expected=((f==t?2u:1u)<<20)|(x<<10)|y;
    };
    tap(155,400,240);
    if(oil){
        tap(400,726,86);tap(1500,715,430);
    }else{
        // Match frame.cpp's new-game tutorial. Continue starts at a different
        // cutscene, without a stick at the scripted gesture time.
        tap(400,692,121);tap(566,720,177);tap(1500,714,429);tap(1975,740,24);
        auto finger=[&](unsigned slot,unsigned action,unsigned x,unsigned y){
            *packet|=uint64_t((action<<20)|(x<<10)|y)<<(32*slot);
        };
        if(f==2175){finger(0,2,140,340);finger(1,2,630,220);}
        if(f==2177){finger(0,3,140,280);finger(1,3,600,220);}
        if(f==2185)finger(1,1,600,220);
        if(f==2235)finger(1,2,640,215);
        if(f==2275){finger(0,1,140,280);finger(1,3,655,215);}
        if(f==2285)finger(1,1,655,215);
        if(f>=2445 && f<=2457)finger(0,f==2445?2:f==2457?1:3,640-40*(f-2445),240);
        r.expected=*packet;
    }
    for(const auto& e:oil?oilEvents:prisonEvents){
        if(e.frame!=f)continue;
        auto encode=[&](unsigned x,unsigned y){return uint64_t((e.action<<20)|(x<<10)|y)<<(32*e.slot);};
        r.expected=encode(e.x,e.y);
        auto x=e.x,y=e.y;
        if(r.custom && ((!oil && !e.slot && f>=3320) || (oil && e.slot && f<=3980))){
            x=oil?779-((799-x)*9+3)/8:4+(x*9+4)/8;
            y=463-((479-y)*9+3)/8;
        }
        *packet=encode(x,y);
    }
    return 4;
}
int resume(void* data){
    auto& r=*static_cast<Run*>(data);
    ++r.resumes;
    return 1;
}
void observe(void* data,const HudControls& controls,uint32_t frame,uint64_t raw,uint64_t sent){
    auto& r=*static_cast<Run*>(data);
    if(frame!=r.frame || sent!=r.expected)r.bad=true;
    ++r.frame;
    r.mapped+=raw!=sent;
    r.events+=sent!=0;
    r.stick=controls.stickDraws;r.fire=controls.fireDraws;
    r.atlas=controls.matched;r.hints=controls.hints;r.hashes=controls.hashes;
    if(raw)std::printf("RD_TOUCH %u %llx %llx %llx stick=%u fire=%u\n",frame,
        (unsigned long long)raw,(unsigned long long)sent,(unsigned long long)r.expected,r.stick,r.fire);
}
void status(void* data,const char* message){
    auto& r=*static_cast<Run*>(data);
    r.status=std::string(message).substr(0,std::string_view(message).find_first_of("\r\n"));
}
}
int main(int argc,char** argv){
    std::setvbuf(stdout,nullptr,_IONBF,0);
    if(argc!=3 || std::strtoul(argv[1],nullptr,10)!=7931887 ||
       std::strtoul(argv[2],nullptr,10)!=328343510)return 2;
    std::vector<uint8_t> elf(7931887),pack(328343510);
    if(!readInput(elf)||!readInput(pack))return 3;
    std::vector<uint32_t> pixels(width*height),reference;
    std::string baseline,baselineStatus;
    for(int i=0;i<3;i++){
        Run r{};r.custom=i==1;
        Live live{nullptr,&r,step,oil?"profile":nullptr,status,width,height,true,""};
        live.resume=resume;live.customControls=r.custom;live.observeControls=observe;
        char report[1024]{};
        int rc=render_session(elf.data(),elf.size(),pack.data(),pack.size(),0,pixels.data(),
                              pixels.size(),report,sizeof report,&live);
        std::string counters(report);
        counters=counters.substr(0,counters.find(" color_bins="));
        if(!i){reference=pixels;baseline=counters;baselineStatus=r.status;}
        unsigned changed=0,leaks=0;
        uint64_t hash=14695981039346656037ull;
        for(unsigned k=0;k<pixels.size();k++){
            hash=(hash^pixels[k])*1099511628211ull;
            if(pixels[k]==reference[k])continue;
            ++changed;
            if(k/width<height/2 || (oil?k%width<width*4/5:k%width>=width/3))++leaks;
        }
        std::printf("RD_HUD %s pass=%d mapped=%u stick=%u fire=%u atlas=%u hashes=%u/%u changed=%u leaks=%u resumes=%u hash=%016llx %s\n",
            oil?"oil":"prison",i,r.mapped,r.stick,r.fire,r.atlas,r.hashes,r.hints,changed,leaks,r.resumes,
            (unsigned long long)hash,report);
        std::printf("RD_STATUS %s\n",r.status.c_str());
        if(rc || r.bad || r.frame!=limit || r.events!=(oil?16u:39u) || r.pause!=r.custom ||
           r.resumes!=r.pause || !counters.starts_with("PASS GLES2 frames="+std::to_string(limit)+" ") ||
           !r.status.starts_with(oil?"save=5 reads=5 writes=0 ":"save=0 reads=2 writes=0 ") ||
           r.status.find("missing=0 errors=0")==std::string::npos)return 4;
        if(counters!=baseline || r.status!=baselineStatus || leaks)return 5;
        if(r.custom){
            if(r.mapped!=(oil?2u:4u) || !(oil?r.fire:r.stick) || !r.atlas ||
               !r.hashes || r.hashes>r.hints || changed<1000)return 6;
        }else if(changed || r.mapped || r.atlas || r.hints || r.fire || r.stick)return 7;
    }
    std::puts("PASS HUD off/on/off, packets, pause, guest counters, audio, read-only saves and pixel bounds");
}
