#pragma once
#include <array>
#include <cstdint>

// Fixed 60 Hz simulation, independent presentation clock. At update k emit
// timestamps in ((k-1)/60, k/60]. No accumulated fractional milliseconds.
// A live presenter must buffer the current pair until both states are known.
struct Cadence {
    static constexpr unsigned simulation=60;
    struct View {
        uint64_t number, timeNs;
        unsigned weight, denominator;
        float alpha()const{return float(weight)/denominator;}
    };
    struct Batch {std::array<View,2> views{}; unsigned count=0;};
    unsigned hz;
    uint64_t ticks=0, presented=0;
    explicit Cadence(unsigned target):hz(target>=simulation && target<=90?target:simulation){}
    Batch advance(){
        Batch out;
        const uint64_t start=ticks*hz, stop=++ticks*hz;
        while((presented+1)*simulation<=stop){
            ++presented;
            uint64_t ns=presented/hz*1000000000ull+(presented%hz)*1000000000ull/hz;
            out.views[out.count++]={presented,ns,unsigned(presented*simulation-start),hz};
        }
        return out;
    }
};
