#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>

namespace layers {
// Stream grammar only. A cut requests a provisional snapshot, never permission
// to compose. C color clear, Z depth-only clear, W opaque with depth writes,
// T other depth-tested geometry, U blended without depth testing.
// F offscreen, P unblended without depth testing, X unknown: reject this frame.
struct Probe {
    enum class Stage { start, cleared, world, overlay, rejected } stage=Stage::start;
    size_t index=0;
    std::optional<size_t> cut;
    bool push(char op){
        const auto here=index++;
        switch(stage){
        case Stage::start:
            if(op=='C'){stage=Stage::cleared;return false;}
            break;
        case Stage::cleared:
            if(op=='W'){stage=Stage::world;return false;}
            break;
        case Stage::world:
            if(op=='W'||op=='T'||op=='Z')return false;
            if(op=='U'){stage=Stage::overlay;cut=here;return true;}
            break;
        case Stage::overlay:
            if(op=='U'||op=='Z')return false;
            break;
        case Stage::rejected:return false;
        }
        cut.reset();stage=Stage::rejected;
        return false;
    }
    std::optional<size_t> candidate()const{return stage==Stage::overlay?cut:std::nullopt;}
};

// Explicit provenance is external to the GL state observer. Include an epoch
// for surface recreation, and a grid ID for viewport, origin and encoding.
struct Surface {
    uint64_t epoch,frame,grid;
    unsigned w,h;
    bool operator==(const Surface&)const=default;
};
struct Evidence {
    Surface scene,final;
    size_t capturedAt;
    bool hostConfirmedBoundary;
    std::optional<Surface> coverage;
};
inline bool canComposite(const Probe& probe,const Surface& expected,const Evidence& e){
    return expected.w&&expected.h&&expected.epoch&&expected.grid&&
           probe.candidate()==e.capturedAt&&e.hostConfirmedBoundary&&e.coverage==expected&&
           expected==e.scene&&expected==e.final;
}
}
