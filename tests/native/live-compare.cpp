// Paired wall-clock runs on an Android pbuffer. No activity, screen interaction
// or persistent game content. The host streams both inputs through adb stdin.
#include "live.h"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <string_view>
#include <vector>

using Clock=std::chrono::steady_clock;
struct Pace {
    Clock::time_point deadline{};
    std::vector<long long> gaps;
    Clock::time_point last{};
};

static int next(void* p,uint32_t f,uint32_t* clock,uint64_t* input,uint32_t) {
    auto& pace=*static_cast<Pace*>(p);
    auto now=Clock::now();
    if(!f)pace.deadline=now;
    if(now<pace.deadline)std::this_thread::sleep_until(pace.deadline);
    now=Clock::now();
    // Match RenderMode.nextDeadline. Never catch up with back-to-back frames.
    constexpr auto interval=std::chrono::nanoseconds(1000000000/60);
    constexpr auto minimum=std::chrono::nanoseconds(1000000000/90);
    pace.deadline=now-pace.deadline>=interval?now+interval:std::max(pace.deadline+interval,now+minimum);
    if(f>=2375-120)pace.gaps.push_back(std::chrono::duration_cast<std::chrono::microseconds>(now-pace.last).count());
    pace.last=now;
    *clock=0;*input=0;
    return 2; // Host elapsed time. Rust supplies only the touch packets.
}
static void status(void*,const char* text) {
    if(std::string_view(text).starts_with("RD_LOAD ")){
        auto line=std::string_view(text).substr(0,std::string_view(text).find('\n'));
        std::printf("%.*s\n",int(line.size()),text);
    }
}
int main(int argc,char** argv){
    std::setvbuf(stdout,nullptr,_IONBF,0);
    if(argc!=3)return 2;
    const auto n=std::strtoul(argv[1],nullptr,10),len=std::strtoul(argv[2],nullptr,10);
    if(n!=7931887 || !len || len>320*1024*1024)return 3;
    std::vector<uint8_t> elf(n),pack(len);
    std::puts("RD_OFFSCREEN reading");
    for(auto* buf:{&elf,&pack}){
        size_t got=0;
        while(got<buf->size()){
            errno=0;
            const auto chunk=std::fread(buf->data()+got,1,buf->size()-got,stdin);
            got+=chunk;
            if(got==buf->size())break;
            std::fprintf(stderr,"input %zu/%zu errno=%d eof=%d\n",got,buf->size(),errno,std::feof(stdin));
            if(!std::ferror(stdin) || (errno!=EINTR && errno!=EAGAIN))return 4;
            std::clearerr(stdin);
        }
    }
    constexpr int width=2436,height=1120;
    std::vector<uint32_t> pixels(width*height);
    for(int i=0;i<2;i++){
        Pace pace;
        Live live{nullptr,&pace,next,"profile",status,width,height,true,""};
        char report[1024]{};
        const int rc=render_session(elf.data(),n,pack.data(),len,0,pixels.data(),pixels.size(),
                                    report,sizeof report,&live);
        std::printf("RD_OFFSCREEN pass=%d %s\n",i,report);
        if(rc || pace.gaps.size()!=120)return 5;
        std::sort(pace.gaps.begin(),pace.gaps.end());
        std::printf("RD_PACE pass=%d n=120 p50us=%lld p95us=%lld maxus=%lld\n",
                    i,pace.gaps[59],pace.gaps[113],pace.gaps.back());
    }
}
