#pragma once
// Opt-in study of a SHA-pinned guest. No font data is exported.
#include <dynarmic/ir/acc_type.h>
#include <map>
#include <vector>
#include <dynarmic/frontend/A32/a32_ir_emitter.h>
#include <dynarmic/frontend/A32/a32_types.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include "glyph-guard.h"
#ifdef RD_GLYPH_PHONE
#include <android/log.h>
constexpr bool glyphTrial=true;
constexpr unsigned glyphStudyFrame=0;
#else
extern unsigned glyphStudyFrame;
extern bool glyphTrial;
#endif
namespace glyphstudy {
using Clock=std::chrono::steady_clock;
struct Record {
    uint32_t face=0,px=0,code=0,flags=0;
    Clock::time_point start;
};
inline thread_local Record pending;
inline thread_local const uint8_t* bytes=nullptr;
inline thread_local uint32_t capacity=0;
inline thread_local uint8_t* scratch=nullptr;
struct Glyph {
    uint32_t rows,width,pitch,mode;
    uint64_t hash;
    std::vector<uint8_t> coverage;
};
inline thread_local std::map<Key,Glyph> cache;
inline thread_local Key key{};
inline thread_local const Glyph* hit=nullptr;
inline thread_local bool eligible=false;
inline thread_local unsigned requests=0,hits=0;
inline thread_local const void* owner=nullptr;
inline void release(const void* cpu){
    if(owner!=cpu)return;
#ifdef RD_GLYPH_BENCH
    std::fprintf(stderr,"RD_GLYPH_RELEASE requests=%u hits=%u entries=%zu\n",requests,hits,cache.size());
#endif
    owner=nullptr;pending={};hit=nullptr;eligible=false;
    bytes=nullptr;capacity=0;scratch=nullptr;
#ifdef RD_GLYPH_PHONE
    cache.clear();
#endif
}
inline bool reset(uint8_t* mem,uint32_t n,uint32_t lo,uint32_t hi){
    pending={};hit=nullptr;eligible=false;requests=hits=0;
    bytes=nullptr;capacity=0;scratch=nullptr;
#ifdef RD_GLYPH_PHONE
    cache.clear();
#else
    if(!glyphTrial)cache.clear(); // Only the desktop test explicitly primes a second session.
#endif
    if(!pageAvailable(mem,n,lo,hi))return false;
#ifdef RD_GLYPH_BENCH
    std::fprintf(stderr,"RD_GLYPH_BEGIN entries=%zu\n",cache.size());
#endif
    bytes=mem;capacity=n;scratch=mem+page;
    return true;
}
inline void store(uint32_t addr,uint32_t v){
    std::memcpy(scratch+(addr-page),&v,4);
}
inline uint32_t load(uint32_t p){
    uint32_t v=0;
    if(bytes && capacity>=4 && p<=capacity-4)std::memcpy(&v,bytes+p,4);
    return v;
}
// The pinned ARM64 backend materializes all three argument slots. Never pass
// an empty IR::Value to PrepareForCall, even for a logically unary callback.
inline void pixel(uint64_t face,uint64_t px,uint64_t){
    pending.face=uint32_t(face);pending.px=uint32_t(px);
}
inline bool identify(const Record& r){
    const bool accepted=FontView{bytes,capacity}.identify(r.face,r.px,r.code,r.flags,key);
#ifndef RD_GLYPH_PHONE
    if(r.face==0 || r.face>capacity-0x84 || r.code<0x4e00 || r.code>0x9fff)return false;
    auto stream=load(r.face+0x68),map=load(r.face+0x5c);
    static thread_local uint32_t lastFace=0,lastSize=0;
    if(lastFace!=r.face || lastSize!=r.px){
        lastFace=r.face;lastSize=r.px;
        auto internal=load(r.face+0x80),size=load(r.face+0x58);
        if(internal && internal<=capacity-32 && size && size<=capacity-24 && stream<=capacity-24 && map<=capacity-12){
            auto slot=load(r.face+0x54);
            std::fprintf(stderr,"GLYPH_GATE accepted=%d slot=%x face=%x sizeFace=%x flags=%x index=%x\n",int(accepted),slot,load(slot+4),load(size),load(internal+28),load(slot+12));
            std::fprintf(stderr,"GLYPH_FACE f=%u px=%u face=%x stream=%x desc=%x read=%x map=%x sig=%x/%x/%x/%x/%x/%x/%x size=%x/%x/%x/%x transform=%x/%x/%x/%x/%x/%x/%x\n",
                glyphStudyFrame,r.px,r.face,stream,load(stream+12),load(stream+20),map,
                load(r.face+4),load(r.face+8),load(r.face+12),load(r.face+16),load(r.face+68),load(map+4),load(map+8),
                size,load(size+12),load(size+16),load(size+20),load(internal),load(internal+4),load(internal+8),
                load(internal+12),load(internal+16),load(internal+20),load(internal+24));
        }
    }
#endif
    return accepted;
}
inline void start(uint64_t face,uint64_t code,uint64_t flags){
    if(face!=pending.face)pending.px=0;
    pending.face=uint32_t(face);pending.code=uint32_t(code);
    pending.flags=uint32_t(flags);pending.start=Clock::now();
    eligible=identify(pending);
    hit=nullptr;
    if(!glyphTrial)return;
    if(eligible){
        auto it=cache.find(key);
        if(it!=cache.end())hit=&it->second;
    }
#ifdef RD_GLYPH_PHONE
    if(eligible){
        hits+=hit!=nullptr;
        if((++requests%100)==0)
            __android_log_print(ANDROID_LOG_INFO,"RDGlyph","requests=%u hits=%u entries=%u",requests,hits,unsigned(cache.size()));
    }
#endif
    store(page,hit?0:pending.face);
    store(page+4,hit?0x52a28f:0x54baa1);
    if(hit){
        store(shadow+0x4c,hit->rows);store(shadow+0x50,hit->width);
        store(shadow+0x54,hit->pitch);store(shadow+0x58,bitmap);
        store(shadow+0x5c,hit->mode);store(shadow+0x60,0);
        std::memcpy(scratch+(bitmap-page),hit->coverage.data(),hit->coverage.size());
    }
}
inline void stop(uint64_t result,uint64_t,uint64_t){
    auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-pending.start).count();
    const auto& r=pending;
    auto slot=r.face<=capacity-0x58?load(r.face+0x54):0;
    if(glyphTrial)store(page+8,hit?shadow:slot);
    if(hit){
#ifndef RD_GLYPH_PHONE
        std::fprintf(stderr,"GLYPH_HIT %u %u %u %llx %lld\n",glyphStudyFrame,r.px,r.code,
            (unsigned long long)hit->hash,(long long)elapsed);
#endif
        return;
    }
    if(result || !slot || slot>capacity-0x70){std::fprintf(stderr,"GLYPH_FAIL %u\n",glyphStudyFrame);return;}
    uint32_t rows=load(slot+0x4c),w=load(slot+0x50),pitch=load(slot+0x54),p=load(slot+0x58);
    if(rows>1024 || w>1024 || pitch>2048 || p>capacity || rows*pitch>capacity-p){
        std::fprintf(stderr,"GLYPH_RANGE %u\n",glyphStudyFrame);return;
    }
    uint64_t hash=14695981039346656037ull;
#ifndef RD_GLYPH_PHONE
    // Compare coverage and metrics, never pointer identities inside the slot.
    auto add=[&](uint8_t b){hash=(hash^b)*1099511628211ull;};
    for(unsigned i=0x18;i<0x58;i++)add(bytes[slot+i]);
    for(unsigned i=0x68;i<0x70;i++)add(bytes[slot+i]);
    for(unsigned j=0;j<rows;j++)for(unsigned i=0;i<std::min(w,pitch);i++)add(bytes[p+j*pitch+i]);
    const bool train=!glyphTrial;
#else
    const bool train=true;
#endif
    auto mode=load(slot+0x5c);
    static thread_local bool sampled=false;
    if(eligible && !sampled){
        sampled=true;
        std::fprintf(stderr,"GLYPH_FORMAT mode=%x pitch=%u palette=%x\n",mode,pitch,load(slot+0x60));
    }
    bool mono=mode==0x10000 && (w+7)/8<=pitch;
    bool gray=mode==0x20100 && w<=pitch;
    Key after{};
    if(train && eligible && FontView{bytes,capacity}.identify(r.face,r.px,r.code,r.flags,after) &&
       after==key && p && w && rows && rows<=32 && w<=32 && pitch<=32 &&
       (mono || gray) && !load(slot+0x60) && cache.size()<2048){
        Glyph g{rows,w,pitch,mode,hash,{bytes+p,bytes+p+rows*pitch}};
        // The original mono path converts each bit to a byte and negates it.
        // Keep the guest's owned slot intact. Its normal gray path borrows this view.
        if(mono){
            g.mode=0x20100;
            g.pitch=w;
            g.coverage.resize(w*rows);
            for(unsigned y=0;y<rows;y++)for(unsigned x=0;x<w;x++)
                g.coverage[y*w+x]=(bytes[p+y*pitch+x/8]&(0x80u>>(x%8)))?255:0;
        }
        auto [it,added]=cache.try_emplace(key,std::move(g));
        if(!added && it->second.hash!=hash)std::abort();
    }
#ifndef RD_GLYPH_PHONE
    std::fprintf(stderr,"GLYPH %u %x %u %u %u %u %u %llx %lld\n",
        glyphStudyFrame,r.face,r.px,r.code,r.flags,w,rows,(unsigned long long)hash,(long long)elapsed);
#endif
}
// Independent check at the bitmap consumer, after the guest's mono conversion.
// Read actual pixels on both paths, never use the hash copied from the cache.
inline void output(uint64_t address){
    const uint32_t b=uint32_t(address);
    if(b>capacity-24)std::abort();
    auto rows=load(b),width=load(b+4),pitch=load(b+8),p=load(b+12);
    if(rows>1024 || width>pitch || pitch>2048 || p>capacity || rows*pitch>capacity-p)
        std::abort();
    uint64_t hash=14695981039346656037ull;
    for(unsigned y=0;y<rows;y++)for(unsigned x=0;x<width;x++)
        hash=(hash^bytes[p+y*pitch+x])*1099511628211ull;
    std::fprintf(stderr,"GLYPH_OUT %u %u %u %u %u %llx\n",glyphStudyFrame,
        pending.px,pending.code,width,rows,(unsigned long long)hash);
}
inline bool translate(uint32_t pc,Dynarmic::A32::IREmitter& ir,uint8_t* mem,uint32_t n){
    using namespace Dynarmic;
    using R=A32::Reg;
    if(!glyphTrial || pc!=0x52a28a)return true;
    if(!scratch || bytes!=mem || capacity!=n)return true;
    auto arg=[&](R reg){return ir.ZeroExtendWordToLong(ir.GetRegister(reg));};
    ir.CallHostFunction(start,arg(R::R0),arg(R::R1),arg(R::R2));
    ir.SetRegister(R::R0,ir.ReadMemory32(ir.Imm32(page),IR::AccType::NORMAL));
    ir.SetRegister(R::LR,ir.Imm32(0x52a28f));
    ir.UpdateUpperLocationDescriptor();
    ir.BXWritePC(ir.ReadMemory32(ir.Imm32(page+4),IR::AccType::NORMAL));
    ir.SetTerm(IR::Term::FastDispatchHint{});
    // Returning false in PreCodeReadHook bypasses the translator's normal
    // cycle charge. The intercepted Thumb BL still costs one tick on a miss.
    ++ir.block.CycleCount();
    return false;
}
inline void observe(uint32_t pc,Dynarmic::A32::IREmitter& ir,const uint8_t* mem,uint32_t n){
    using R=Dynarmic::A32::Reg;
#ifndef RD_GLYPH_PHONE
    if(pc==0x52a2b0)ir.CallHostFunction(output,ir.ZeroExtendWordToLong(ir.GetRegister(R::R6)));
#endif
    if(glyphTrial && pc==0x52a29a)
        ir.SetRegister(R::R6,ir.ReadMemory32(ir.Imm32(page+8),Dynarmic::IR::AccType::NORMAL));
    if(pc!=0x52a280 && pc!=0x52a28a && pc!=0x52a28e)return;
    bytes=mem;capacity=n;
    auto arg=[&](R reg){return ir.ZeroExtendWordToLong(ir.GetRegister(reg));};
    if(pc==0x52a280)ir.CallHostFunction(pixel,arg(R::R0),arg(R::R2),ir.Imm64(0));
    if(pc==0x52a28a)ir.CallHostFunction(start,arg(R::R0),arg(R::R1),arg(R::R2));
    if(pc==0x52a28e)ir.CallHostFunction(stop,arg(R::R0),ir.Imm64(0),ir.Imm64(0));
}
}
