#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace color_lut {
// RGBA8 cube, red fastest, then green, then blue. Keep a neutral reference
// alongside the grade so an identity pass can test sampler precision.
using Cube=std::array<uint8_t,16*16*16*4>;
inline Cube mildContrast(){
    Cube cube{};
    for(int i=0;i<4096;++i){
        float r=float(i%16)/15,g=float((i/16)%16)/15,b=float(i/256)/15;
        float y=.299f*r+.587f*g+.114f*b;
        float lift=.030f*(1-y),contrast=.105f*(y-.5f)*4*y*(1-y);
        auto channel=[&](float c,float tint){
            return uint8_t(std::lround(255*std::clamp(c+.08f*(c-y)+lift+contrast+tint*y,0.f,1.f)));
        };
        cube[4*i]=channel(r,.016f);cube[4*i+1]=channel(g,.003f);
        cube[4*i+2]=channel(b,-.012f);cube[4*i+3]=255;
    }
    return cube;
}
inline auto strips(const Cube& cube){
    std::array<uint8_t,256*32*4> pixels{};
    for(int b=0;b<16;b++)for(int g=0;g<16;g++)for(int r=0;r<16;r++){
        size_t i=4*(r+16*b+256*g);
        std::copy_n(&cube[4*(r+16*g+256*b)],4,&pixels[i]);
        auto identity=&pixels[i+cube.size()];
        identity[0]=17*r;identity[1]=17*g;identity[2]=17*b;identity[3]=255;
    }
    return pixels;
}
}
