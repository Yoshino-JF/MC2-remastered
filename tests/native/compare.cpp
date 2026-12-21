// No guest assets. A tiny caller transfers to a real import stub, then returns
// through the scheduler sentinel. Exercise both instruction sets on both ends.
#include "cpu.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

namespace {
constexpr uint32_t base=0x20000, slot=0x10000, done=0x1fff0, a=0x21000,b=0x21400;
unsigned cases=0;
void check(bool ok,const char* label){
    if(!ok){std::fprintf(stderr,"FAIL case %u %s\n",cases,label);std::exit(2);}
}
using Cpu=std::unique_ptr<rd_cpu,decltype(&rd_destroy)>;
}
int main(){
    std::setvbuf(stdout,nullptr,_IONBF,0);
    std::vector<uint8_t> mem(0x24000);
    auto word=[&](uint32_t pc,uint32_t op){std::memcpy(mem.data()+pc,&op,4);};
    word(base,0xe12fff13);       // A32 bx r3
    word(base+4,0x47184718);     // Thumb bx r3
    word(base+8,0xe12fff14);     // A32 bx r4
    word(base+12,0x47204720);    // Thumb bx r4
    word(base+16,0xe1a00005);  // mov r0,r5
    word(base+20,0xe12fff33);  // blx r3
    word(base+24,0xe2566001);  // subs r6,r6,#1
    word(base+28,0x1afffffb);  // bne base+16
    word(base+32,0xe12fff14);  // bx r4
    Cpu cpu(rd_create_live(mem.data(),uint32_t(mem.size()),base,base+36),rd_destroy);
    check(bool(cpu),"create");
    for(unsigned k=1;k<=4;++k)check(rd_bind_compare(cpu.get(),slot+4*k,k),"bind");
    check(!rd_bind_compare(cpu.get(),slot+4,2) && !rd_bind_compare(cpu.get(),done,1) &&
          !rd_bind_compare(cpu.get(),slot+2,1) && !rd_bind_compare(cpu.get(),slot,5),"invalid bind");
    for(unsigned m=0;m<8;++m){
        const unsigned caller=m&1,callee=(m>>1)&1,ret=(m>>2)&1;
        auto run=[&](unsigned kind,unsigned p,unsigned q,unsigned n,int expected,bool fallback=false){
            ++cases;
            rd_state s{};
            for(unsigned i=0;i<64;++i)s.s[i]=0xff001234+i;
            s.r[0]=p;s.r[1]=q;s.r[2]=n;s.r[3]=(slot+kind*4)|callee;s.r[4]=done;
            for(unsigned i=5;i<14;++i)s.r[i]=0xabcd0000+i;
            s.r[14]=(base+8+4*ret)|ret;s.r[15]=base+4*caller;
            s.cpsr=0xa8000010|(caller<<5);
            const auto before=s;
#if defined(RD_COMPARE_PROBE)
            auto count=rd_compare_count(cpu.get());
#endif
            const int rc=rd_run(cpu.get(),&s,64);
            check(rc==RD_HOST,"scheduler return");
            check(s.r[15]==(fallback?slot+4*kind:done),"pc");
#if defined(RD_COMPARE_PROBE)
            check(rd_compare_count(cpu.get())==count+!fallback,"count");
#endif
            check(s.r[0]==(fallback?p:uint32_t(expected)),"result");
            check(std::equal(s.r+1,s.r+15,before.r+1),"preserved registers");
            check(std::equal(s.s,s.s+64,before.s) && s.fpscr==before.fpscr,"float state");
            check(s.cpsr==(0xa8000010u|(fallback?callee<<5:0u)),"flags");
        };
        std::memcpy(mem.data()+a,"ABCd",5);std::memcpy(mem.data()+b,"abcE",5);
        run(1,a,b,0,-32);run(2,a,b,1,-32);run(3,a,b,0,-1);run(4,a,b,3,0);
        run(4,a,b,4,-1);run(2,0xffffffff,0xffffffff,0,0);run(1,a,a,0,0);
        run(1,a+4,b,0,-97);run(3,b,a+4,0,97);run(0,a,b,0,0,true);
        mem[a]=255;mem[b]=128;run(3,a,b,0,127);run(1,b,a,0,-127);
        std::fill_n(mem.data()+a,257,'x');std::fill_n(mem.data()+b,257,'x');
        run(2,a,b,256,0);run(4,a,b,257,0,true);run(1,a,b,0,0,true);
        mem[a+255]=0;run(3,a,b,0,-120);
        mem.back()='x';run(1,uint32_t(mem.size()-1),b,0,0,true);
        run(1,a,0xffffff00,0,0,true);run(4,uint32_t(mem.size()-1),b,1,0);
    }
    std::printf("PASS %u A32/Thumb compare cases, exact results, flags, preservation and fallback\n",cases);
    Cpu reference(rd_create_live(mem.data(),uint32_t(mem.size()),base,base+36),rd_destroy);
    check(bool(reference),"reference create");
    std::memcpy(mem.data()+a,"Scene",6);std::memcpy(mem.data()+b,"scene",6);
    for(unsigned budget:{32u,4096u,7u,13u,23u}){
        auto loop=[&](rd_cpu* c){
            rd_state s{};
            s.r[1]=b;s.r[3]=slot+12;s.r[4]=done;s.r[5]=a;s.r[6]=100000;
            s.r[15]=base+16;s.cpsr=0x10;
            uint64_t ticks=0;unsigned exits=0,landings=0;
            const auto start=std::chrono::steady_clock::now();
            for(;;){
                int rc=rd_run(c,&s,budget);
                ticks+=std::max<uint64_t>(rd_ticks(c),1);
                check(++exits<200000,"loop limit");
                // The outer scheduler dispatches import PCs before calling
                // rd_run again. A second rd_run here would hide a lost tick.
                if(rc==RD_BUDGET){
                    if(s.r[15]>=base)continue;
                    ++landings;
                }else check(rc==RD_HOST,"loop return");
                if(s.r[15]==done)break;
                check(s.r[15]==slot+12 && s.r[0]==a && s.r[14]==base+24,"loop fallback");
                s.r[0]=0;s.r[15]=s.r[14];s.cpsr&=~32u;
            }
            check(!s.r[0] && !s.r[6],"loop final state");
            const auto elapsed=std::chrono::steady_clock::now()-start;
            std::printf("budget=%u exits=%u landing=%u ticks=%llu us=%lld\n",budget,exits,landings,(unsigned long long)ticks,
                (long long)std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count());
            return ticks;
        };
        // The control receives the known answer for free, so it only pays for
        // leaving and re-entering the JIT. The fast path actually compares bytes.
        const auto ref=loop(reference.get()),fast=loop(cpu.get());
        check(ref==500002 && ref==fast,"guest tick drift");
    }
}
