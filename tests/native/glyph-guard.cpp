// Synthetic memory only. No font, live game, Android SDK or JIT required.
#include "glyph-guard.h"
#include <memory>
#include <cstdio>
#include <cstdlib>
using namespace glyphstudy;
static unsigned count;
static void check(bool ok){
    ++count;
    if(!ok){std::fprintf(stderr,"FAIL glyph guard %u\n",count);std::exit(1);}
}
int main(){
    constexpr uint32_t n=0x20000000,lo=0x100000,hi=0x600000;
    std::unique_ptr<uint8_t[]> memory(new uint8_t[n]);
    uint8_t* mem=memory.get();
    std::memset(mem,0,0x210000);
    check(pageAvailable(mem,n,lo,hi));
    check(!pageAvailable(nullptr,n,lo,hi));
    check(!pageAvailable(mem,page+4095,lo,hi));
    check(!pageAvailable(mem,n,lo-16,hi));
    check(!pageAvailable(mem,n,lo,0x550b74));
    check(!pageAvailable(mem,n,lo,0x900000));
    for(auto pos:{page,page+8,shadow,bitmap,page+4095}){
        mem[pos]=123;
        check(!pageAvailable(mem,n,lo,hi) && mem[pos]==123);
        mem[pos]=0;
    }
    constexpr uint32_t face=0x200000,slot=face+256,size=slot+256,map=size+256,
        stream=map+256,internal=stream+256,desc=internal+256;
    auto put=[&](uint32_t p,uint32_t v){std::memcpy(mem+p,&v,4);};
    put(face+8,0xa3b);put(face+16,0x9309);put(face+68,0x3da0400);
    put(face+0x54,slot);put(face+0x58,size);put(face+0x5c,map);
    put(face+0x68,stream);put(face+0x80,internal);
    put(stream+4,14125020);put(stream+12,desc);put(stream+20,0x550b75);
    put(slot+4,face);put(size,face);put(map,face);put(map+4,0x756e6963);put(map+8,0xa0003);
    put(internal+4,0x10000);put(internal+16,0x10000);
    FontView view{mem,n};
    Key key{};
    auto identify=[&](uint32_t px=12,uint32_t code=0x4e00,uint32_t flags=4){
        return view.identify(face,px,code,flags,key);
    };
    for(uint32_t px=10;px<=14;++px){
        put(size+12,px*0x10001);put(size+16,px*0x1000);put(size+20,px*0x1000);
        check(identify(px) && identify(px,0x9fbb));
        check(!identify(px,0x4dff) && !identify(px,0x9fbc) && !identify(px,0x9fff));
        check(!identify(px,0x4e00,0) && !identify(px==12?13:12));
    }
    put(size+12,0xc000c);put(size+16,0xc000);put(size+20,0xc000);
    check(identify());
    const auto original=key;
    for(auto p:{face+4,face+8,face+12,face+16,face+68,face+0x54,face+0x58,face+0x5c,
                face+0x68,face+0x80,stream,stream+4,stream+20,slot+4,size,size+12,size+16,
                size+20,map,map+4,map+8,internal,internal+4,internal+8,internal+12,
                internal+16,internal+20,internal+24,internal+28}){
        auto old=view.word(p);
        put(p,old^1);check(!identify());put(p,old);
    }
    for(auto p:{face+0x54,face+0x58,face+0x5c,face+0x68,face+0x80,stream+12}){
        auto old=view.word(p);
        for(uint32_t v:{0u,page,n-1,0xfffffffcu}){
            put(p,v);check(!identify());
        }
        put(p,old);
    }
    put(stream+12,desc+4);
    check(identify() && key!=original);
    check(!view.identify(0xfffffffc,12,0x4e00,4,key));
    check(!FontView{mem,1}.identify(face,12,0x4e00,4,key));
    std::printf("PASS %u glyph guard checks, page conflicts, bounds, instance, transform, cmap and size\n",count);
}

