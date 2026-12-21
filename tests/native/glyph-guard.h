#pragma once
// Private to the pinned MC2 font experiment. Off by default.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace glyphstudy {
constexpr uint32_t page=0x30000,shadow=page+128,bitmap=shadow+0x80;
static_assert(page%4096==0 && page>=0x20000 && page+4096<=0x100000);
static_assert(bitmap+32*32<=page+4096);
inline bool pageAvailable(const uint8_t* mem,uint32_t n,uint32_t begin,uint32_t end){
    // Only accept the original memory map, never the divide experiment or a
    // custom image. Check before installing ANY translated scratch-page reads.
    return mem && n==0x20000000 && begin==0x100000 && end>0x550b75 && end<=0x800000 &&
           std::all_of(mem+page,mem+page+4096,[](uint8_t x){return x==0;});
}
using Key=std::array<uint32_t,10>;
struct FontView {
    const uint8_t* bytes;
    uint32_t capacity;
    bool span(uint32_t p,uint32_t length) const {
        return bytes && p>=0x100000 && !(p&3) && p<=capacity && length<=capacity-p;
    }
    uint32_t word(uint32_t p) const {
        uint32_t value=0;
        if(span(p,4))std::memcpy(&value,bytes+p,4);
        return value;
    }
    bool identify(uint32_t face,uint32_t px,uint32_t code,uint32_t flags,Key& key) const {
        // glyph-identity.py verifies the selected cmap. The last 68 CJK
        // codepoints in this block are absent, even on a successful FT call.
        if(flags!=4 || px<10 || px>14 || code<0x4e00 || code>0x9fbb || !span(face,0x84))
            return false;
        const auto slot=word(face+0x54),size=word(face+0x58),map=word(face+0x5c);
        const auto stream=word(face+0x68),internal=word(face+0x80);
        if(!span(slot,0x70) || !span(size,24) || !span(map,12) || !span(stream,24) ||
           !span(internal,32))return false;
        // Callback-backed wqyzenhei.ttf. The importer verifies all bytes of
        // the pack. Only this stream size, reader, face and Unicode map qualify.
        if(word(stream) || word(stream+4)!=14125020 || word(stream+20)!=0x550b75 ||
           !span(word(stream+12),4) || word(face+4) || word(face+8)!=0xa3b ||
           word(face+12) || word(face+16)!=0x9309 || word(face+68)!=0x3da0400 ||
           word(map)!=face || word(map+4)!=0x756e6963 || word(map+8)!=0xa0003 ||
           word(size)!=face || word(slot+4)!=face)return false;
        // Validate the active size after the guest's pixel-size call. A stale
        // requested size is not a usable substitute for both ppem and scales.
        if(word(size+12)!=px*0x10001 || word(size+16)!=px*0x1000 ||
           word(size+20)!=px*0x1000)return false;
        constexpr std::array<uint32_t,8> identity={0,0x10000,0,0,0x10000,0,0,0};
        for(unsigned i=0;i<identity.size();i++)
            if(word(internal+4*i)!=identity[i])return false;
        key={px,code,face,slot,size,map,stream,word(stream+12),internal,word(face+0x60)};
        return true;
    }
};
}

