// The same candidate Rust archive and CPU as the APK. Verify actual AAudio
// lifetimes, including stop before the first render and reopening in process.
#include "live.h"
#include "bench-input.h"
#include <aaudio/AAudio.h>
#include <cstdlib>
#include <string>
#include <algorithm>
#include <atomic>

namespace {
constexpr unsigned limit=2375;
struct Run {
    int pass;
    unsigned seen=0, suspends=0, resumes=0, retry=~0u;
    bool invalid=false;
    std::string status;
};
unsigned starts,closes,errors;
std::atomic<unsigned> callbacks{0};
std::string guest;
int guestRc;
int step(void* user,uint32_t f,uint32_t* clock,uint64_t* input,uint32_t){
    auto& r=*static_cast<Run*>(user);
    if(r.seen!=f || starts!=closes+1){r.invalid=true;return -1;}
    if(f==limit)return 0;
    if(r.retry!=f && ((r.pass==1 && (f==0 || f==155 || f==156 || f==400 || f==451 ||
            f==1500 || f==1508 || f==1800 || f==2200)) || (r.pass==2 && !f) || (r.pass==3 && f==300))){
        r.retry=f;++r.suspends;
        return 3;
    }
    ++r.seen;
    *clock=f*1000/60;
    *input=0;
    auto tap=[&](unsigned t,unsigned x,unsigned y){
        if(f==t || f==t+6)*input=((f==t?2u:1u)<<20)|(x<<10)|y;
    };
    tap(155,400,240);tap(400,726,86);tap(1500,715,430);
    return 4;
}
int resume(void* user){
    auto& r=*static_cast<Run*>(user);
    if(starts!=closes || r.retry!=r.seen || ++r.resumes!=r.suspends){
        r.invalid=true;return -1;
    }
    return r.pass==1?1:0;
}
void status(void* user,const char* s){
    auto& r=*static_cast<Run*>(user);
    r.status=std::string(s).substr(0,std::string(s).find('\n'));
}
}
extern "C" void lifecycle_callback(){callbacks.fetch_add(1,std::memory_order_relaxed);}
extern "C" aaudio_result_t __real_AAudioStream_requestStart(AAudioStream*);
extern "C" aaudio_result_t __real_AAudioStream_close(AAudioStream*);
extern "C" aaudio_result_t __wrap_AAudioStream_requestStart(AAudioStream* stream){
    auto rc=__real_AAudioStream_requestStart(stream);
    if(rc==AAUDIO_OK)++starts;else ++errors;
    return rc;
}
extern "C" aaudio_result_t __wrap_AAudioStream_close(AAudioStream* stream){
    auto rc=__real_AAudioStream_close(stream);
    if(rc==AAUDIO_OK)++closes;else ++errors;
    return rc;
}
extern "C" int __real_rd_preview(const uint8_t*,size_t,const uint8_t*,size_t,void*,uint32_t,char*,size_t);
extern "C" int __wrap_rd_preview(const uint8_t* elf,size_t n,const uint8_t* pack,size_t len,
                                   void* ctx,uint32_t frames,char* log,size_t size){
    guestRc=__real_rd_preview(elf,n,pack,len,ctx,frames,log,size);
    guest=log;
    return guestRc;
}
int main(int argc,char** argv){
    std::setvbuf(stdout,nullptr,_IONBF,0);
    if(argc!=3)return 2;
    auto n=std::strtoul(argv[1],nullptr,10),len=std::strtoul(argv[2],nullptr,10);
    if(n!=7931887 || len!=328343510)return 3;
    std::vector<uint8_t> elf(n),pack(len);
    if(!readInput(elf)||!readInput(pack))return 4;
    constexpr int width=2436,height=1120;
    std::vector<uint32_t> pixels(width*height);
    std::string baseline;
    uint64_t expected=0;
    for(int i=0;i<5;++i){
        Run r{};r.pass=i;
        starts=closes=errors=0;callbacks.store(0);guest.clear();guestRc=-1;
        Live live{nullptr,&r,step,"profile",status,width,height,true,""};
        live.resume=resume;
        char report[1024]{};
        const int rc=render_session(elf.data(),n,pack.data(),len,0,pixels.data(),pixels.size(),report,sizeof report,&live);
        uint64_t hash=14695981039346656037ull;
        for(auto p:pixels)hash=(hash^p)*1099511628211ull;
        auto count=callbacks.load();
        std::printf("RD_LIFE pass=%d seen=%u suspends=%u resumes=%u opened=%u closed=%u callbacks=%u errors=%u hash=%016llx guest=%d %s\n",
                i,r.seen,r.suspends,r.resumes,starts,closes,count,errors,(unsigned long long)hash,guestRc,guest.c_str());
        std::printf("RD_RESULT pass=%d %s\nRD_STATUS pass=%d %s\n",i,report,i,r.status.c_str());
        const unsigned frames=i==2?0:i==3?300:limit;
        if(guestRc || !guest.starts_with("frames="+std::to_string(frames)+" ") ||
            r.invalid || r.seen!=frames || r.suspends!=r.resumes || errors || starts!=closes ||
            starts!=(i==1?10u:1u) || r.suspends!=(i==1?9u:(i==2 || i==3)?1u:0u))return 5;
        if(i==2){
            // The offscreen validator must reject an untouched buffer. Use
            // the independently captured native result for this zero-frame exit.
            if(!rc || !std::string(report).starts_with("FAIL no visible frame draws=0 ") ||
               !guest.ends_with("touches=0"))return 6;
            continue;
        }
        if(rc || !count || r.status.find("writes=0 ")==std::string::npos ||
           r.status.find("audio=1 ")==std::string::npos || r.status.find("missing=0 errors=0")==std::string::npos)return 7;
        if(i==3){if(!guest.ends_with("touches=2"))return 8;continue;}
        if(!guest.ends_with("touches=6") || r.status.find("save=2 ")==std::string::npos)return 9;
        if(!i){baseline=report;expected=hash;}
        if(baseline!=report || hash!=expected)return 10;
    }
    std::puts("PASS lifecycle reference, nine resumes, two suspended exits and fresh replay");
}
