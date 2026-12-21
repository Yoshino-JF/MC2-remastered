// Geometry-only checks for the optional desktop probe. No game data required.
#include <GLES2/gl2.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <array>
#include <vector>
#include <algorithm>
#include <unordered_map>
constexpr uint64_t capacity=512ull<<20;
#include "draw-study.h"

int main(){
    using P=DrawStudy::Point;
    const P a{0,0},b{0.5,0},c{0.5,0.75},d{0,0.75};
    std::vector<unsigned char> mask(16*8,0);
    auto area=[&](){return std::count(mask.begin(),mask.end(),1);};
    DrawStudy::cover(mask,16,8,a,b,c);
    DrawStudy::cover(mask,16,8,d,c,a);
    if(area()!=48)return 1;
    DrawStudy::cover(mask,16,8,c,b,a);
    DrawStudy::cover(mask,16,8,d,d,d);
    if(area()!=48)return 2;
    for(int y=0;y<8;y++)for(int x=0;x<16;x++)
        if(bool(mask[16*y+x])!=(x<8 && y<6))return 3;
    std::fill(mask.begin(),mask.end(),0);
    DrawStudy::cover(mask,16,8,{-0.01,0},{1.01,0},{1.01,1});
    DrawStudy::cover(mask,16,8,{-0.01,0},{1.01,1},{-0.01,1});
    if(area()!=128)return 4;
    std::puts("PASS UV coverage: rectangle, overlap, winding, clipping and degenerate triangles");
}
