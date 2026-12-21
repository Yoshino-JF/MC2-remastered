#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>
#include <vector>
#include <cstring>
#include <stdexcept>

// Each draw gets its own snapshot. Two attributes may point into the same
// interleaved array. Never merge across draws: the guest can reuse memory.
struct VertexSnapshot {
    struct Slice {uint32_t address;size_t length,id;};
    std::vector<uint8_t> bytes;
    size_t used=0;
    static constexpr size_t limit=16u<<20;
    template<class Copy>
    bool append(std::array<Slice,32>& spans,size_t count,size_t budget,Copy source,
                std::array<size_t,32>& offsets){
        if(count>spans.size())return false;
        std::sort(spans.begin(),spans.begin()+count,
                  [](const Slice& a,const Slice& b){return a.address<b.address;});
        for(size_t i=0;i<count;){
            size_t j=i;
            const size_t lo=spans[i].address;
            size_t end=lo;
            while(j<count && spans[j].address<=end){
                auto& s=spans[j];
                if(!s.length || s.length>limit || s.id>=count)return false;
                end=std::max(end,size_t(s.address)+s.length);
                ++j;
            }
            // Preserve the low address bits, including unaligned byte streams.
            const size_t base=used+((lo-used)&3u);
            if(base>budget || end-lo>budget-base)return false;
            const auto n=end-lo;
            if(bytes.size()<base+n)bytes.resize(base+n);
            std::memcpy(bytes.data()+base,source(uint32_t(lo),n),n);
            for(size_t k=i;k<j;k++)offsets[spans[k].id]=base+(spans[k].address-lo);
            used=base+n;
            i=j;
        }
        return true;
    }
};
