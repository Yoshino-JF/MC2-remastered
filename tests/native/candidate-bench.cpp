// Test the candidate's actual Rust archive and CPU library without per-import
// probes. Only the caller knows the scripted input, clock and frame timings.
#include "live.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "bench-input.h"

namespace {
using Clock=std::chrono::steady_clock;
#ifdef RD_FONT_BENCH
constexpr uint32_t endFrame=2375;
#else
constexpr uint32_t endFrame=1300;
#endif
struct Trial {
    Clock::time_point last;
    long long us[endFrame+1]{};
    std::string status;
};
int step(void* user,uint32_t f,uint32_t* clock,uint64_t* packet,uint32_t){
    auto& trial=*static_cast<Trial*>(user);
    auto now=Clock::now();
    if(f>endFrame)return -1;
    if(f)trial.us[f]=std::chrono::duration_cast<std::chrono::microseconds>(now-trial.last).count();
    if(f==endFrame)return 0;
    *clock=f*1000/60;
    *packet=0;
    auto tap=[&](unsigned at,unsigned x,unsigned y){
        if(f==at || f==at+6)*packet=((f==at?2u:1u)<<20)|(x<<10)|y;
    };
    tap(155,400,240);
    tap(400,726,86);
#ifdef RD_FONT_BENCH
    tap(1500,715,430);
#endif
    trial.last=Clock::now();
    return 4; // fixed clock, no frame interpolation or window
}
void status(void* user,const char* msg){
    auto& trial=*static_cast<Trial*>(user);
    trial.status=msg;
    trial.status.resize(trial.status.find_first_of("\r\n")<trial.status.size()?
                        trial.status.find_first_of("\r\n"):trial.status.size());
}
}
int main(int argc,char** argv){
    if(argc!=3)return 2;
    auto n=std::strtoul(argv[1],nullptr,10),len=std::strtoul(argv[2],nullptr,10);
    if(n!=7931887 || !len || len>320*1024*1024)return 3;
    std::vector<uint8_t> elf(n),pack(len);
    if(!readInput(elf)||!readInput(pack))return 4;
    constexpr int width=2436,height=1120;
    std::vector<uint32_t> pixels(width*height);
    for(int pass=0;pass<2;++pass){
        Trial trial{};
        Live live{nullptr,&trial,step,"profile",status,width,height,true,""};
        char report[1024]{};
        int rc=render_session(elf.data(),n,pack.data(),len,0,pixels.data(),pixels.size(),
                              report,sizeof report,&live);
        uint64_t hash=14695981039346656037ull;
        for(auto p:pixels)hash=(hash^p)*1099511628211ull;
        std::printf("RD_CANDIDATE pass=%d %s hash=%016llx %s\n",pass,report,
                    (unsigned long long)hash,trial.status.c_str());
        std::printf("RD_TIMES first=430");
        for(unsigned i=430;i<=470;i++)std::printf(" %lld",trial.us[i]);
        std::puts("");
#ifdef RD_FONT_BENCH
        std::printf("RD_FONT_TIMES f1508=%lld\n",trial.us[1508]);
#endif
        std::fflush(stdout);
        if(rc)return 5;
    }
}

