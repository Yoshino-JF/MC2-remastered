#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstddef>

// No game addresses or scene IDs. Input matrices are column-major, in clip space.
// Bounds are conservative thresholds for the desktop MC2 experiment.
namespace motion {
using Matrix=std::array<float,16>;
enum class Match { Ignore, Still, Blend, Cut };
inline float norm2(const Matrix& m,int row){
    return m[row]*m[row]+m[row+4]*m[row+4]+m[row+8]*m[row+8];
}
inline bool perspective(const Matrix& m){
    for(float x:m)if(!std::isfinite(x))return false;
    const float w=norm2(m,3);
    return w>0.95f && w<1.05f;
}
inline Match compare(const Matrix& a,const Matrix& b){
    if(!perspective(a) || !perspective(b))return Match::Ignore;
    // A sudden scope/FOV change can pass a component-wise motion test.
    for(int row:{0,1}){
        float p=norm2(a,row),q=norm2(b,row);
        if(!(p>1e-6f && q>1e-6f))return Match::Ignore;
        if(p>q*1.125f || q>p*1.125f)return Match::Cut;
    }
    bool moved=false;
    for(int i=0;i<16;i++){
        float d=std::abs(b[i]-a[i]);
        if(d>=(i<12?0.18f:160.f))return Match::Cut;
        moved|=d>0.000001f;
    }
    return moved?Match::Blend:Match::Still;
}
// A single moving prop must not suspend interpolation for the whole scene.
// Count only uniquely identified meshes. A new scene with few surviving
// identities also invalidates camera history.
struct Votes {
    unsigned matched=0,cuts=0;
    void observe(Match result){
        if(result==Match::Ignore)return;
        ++matched;
        if(result==Match::Cut)++cuts;
    }
    bool discontinuity(std::size_t past,std::size_t now)const{
        return (cuts>=3 && cuts*2>=matched) ||
               (past>=6 && now>=6 && matched*4<past && matched*4<now);
    }
};
}
