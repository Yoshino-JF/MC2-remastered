#pragma once
// A01 desktop-only, registered to the existing l1_m16 UVs. No mesh or alpha changes.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace rail_study {
constexpr int side=2048;
constexpr int x0=183, x1=338, y0=126, y1=144;
constexpr int width=(x1-x0)*2,height=(y1-y0)*2;
inline unsigned bake(const std::vector<uint8_t>& atlas, const std::vector<int8_t>& detail,
                     std::vector<uint8_t>& patch) {
    if(detail.size()!=size_t(side)*side || atlas.size()!=4*detail.size())
        throw std::runtime_error("rail study expects a 2x A01 atlas");
    // Half-texel samples. Each groove starts at U=187 + 7k. End after the last
    // visible cut, leaving the rear pad smooth. The asymmetric bevel faces the light.
    constexpr std::array<float,14> profile={
        .47f,.23f,.18f,.19f,.22f,.31f, 1.62f,1.16f,1.06f,1.02f,1.f,.98f,.96f,1.19f
    };
    const auto sat=[](float a){return std::clamp(a,0.f,1.f);};
    patch.resize(width*height*4);
    unsigned changed=0;
    for(int j=2*y0;j<2*y1;j++)for(int i=2*x0;i<2*x1;i++){
        float u=(i+.5f)*.5f, v=(j+.5f)*.5f;
        int k=j*side+i;
        auto p=atlas.data()+4*k;
        auto dst=patch.data()+4*((j-2*y0)*width+i-2*x0);
        dst[3]=p[3];
        float edge=std::min(v-126.3f,141.9f-v);
        float mask=sat((u-x0)*.6f)*sat((x1-u)*.7f)*sat((v-126.1f)*1.4f)*sat((144.f-v)*1.3f);
        int phase=(i-2*180)%14;
        float shape=u<309.f?profile[phase]:1.f;
        float light=39.f+28.f*sat((282.f-u)/99.f)-6.f*sat((u-309.f)/8.f);
        // Rolled shoulders and a narrow specular lip. Keep the end cap uncut.
        float shoulder=1.f+.65f*sat(1.f-std::abs(edge-.15f)/.85f);
        if(edge<0)shoulder=1.58f+.28f*edge;
        float brushed=.45f*detail[k]+.24f*detail[k-1]+.13f*detail[k+1];
        float wear=.55f*detail[k-side]+.28f*detail[k+side];
        float l=light*shape*shoulder+brushed*std::min(1.f,shape);
        if(shape>1.15f)l+=wear*1.6f;
        if(u>=309.f)l+=2.5f*sat(1.f-std::abs(v-134.f)/6.f);
        bool diff=false;
        for(int c=0;c<3;c++){
            float target=l*(c==0?.96f:c==1?1.f:1.025f);
            auto out=uint8_t(std::clamp(std::lround(p[c]+mask*(target-p[c])),0l,255l));
            diff|=out!=p[c];
            dst[c]=out;
        }
        changed+=diff;
    }
    return changed;
}
}
