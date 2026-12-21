#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include "hud-layout.h"

static uint64_t point(unsigned action,unsigned x,unsigned y){
    return (action<<20)|(x<<10)|y;
}
int main(){
    using H=HudLayout;
    const H::Bounds fire{22,598,162,734},pressed{24,748,164,884},aim{132,1048,218,1136};
    auto group=[&](H::Bounds state){
        H::Group g;
        g.add(30,{935,415,1048,473},{212,4,374,86},1024,471);
        g.add(12,{1048,415,1069,473},{518,4,548,86},1024,471);
        g.add(18,{961,418,1022,480},aim,1024,471);
        assert(!g.valid());
        g.add(0,{895,336,1000,438},state,1024,471);
        return g;
    };
    auto g=group(fire);
    assert(g.valid() && group(pressed).valid() && !group({0,0,1,1}).valid());
    g.add(36,{897,336,1002,438},pressed,1024,471);
    assert(!g.valid());
    auto moved=group(fire);
    moved.add(42,{1,2,106,104},fire,1024,471);
    assert(!moved.valid());
    H h;
    auto down=point(2,706,369), original=point(2,734,395);
    auto left=point(2,140,340);
    h.drawn=true;h.finish();
    assert(h.input(left|(down<<32))==(left|(down<<32)));
    h.enabled=true;
    assert(h.input(down)==down); // last displayed frame was unmodified
    h.drawn=true;h.finish();
    // The transformed left/top bound can round down to an integer grid point.
    assert(h.input(point(2,611,262))==point(2,650,300));
    assert(h.input(point(1,611,262))==point(1,650,300));
    // A new touch in the vacated strip must not be clamped onto an old button.
    assert(h.input(left|(point(2,798,400)<<32))==left);
    assert(h.input(point(3,706,369)<<32)==0);
    assert(h.input(point(1,706,369)<<32)==0);
    assert(h.input(left|(down<<32))==(left|(original<<32)));
    h.finish(); // transient cut during a drag must not change its mapping
    assert(h.input(point(3,720,370)|(point(3,706,369)<<32))==
           (point(3,720,370)|(point(3,734,395)<<32)));
    assert(h.input(point(1,706,369)<<32)==(point(1,734,395)<<32));
    assert(h.input(down<<32)==(down<<32));
    h.drawn=true;h.finish();
    assert(h.input(down)==original);
    h.reset();
    assert(h.input(point(1,706,369))==point(1,706,369) && !h.visible);
    for(int axis=0;axis<2;axis++){
        for(int i=H::minPoint[axis];i<=H::last[axis];i++){
            int physical=int(H::project(i,axis,H::last[axis]+1)+0.5f);
            assert(H::inverse(physical,axis)==i);
        }
    }
    h.drawn=true;h.finish();
    for(int x=650;x<=799;++x)for(int y=300;y<=479;++y){
        int px=int(H::project(x,0,800)+0.5f),py=int(H::project(y,1,480)+0.5f);
        assert(h.input(point(2,px,py))==point(2,x,y));
        assert(h.input(point(1,px,py))==point(1,x,y));
    }
    for(int x=0;x<800;++x)for(int y=0;y<480;++y){
        if(x<611 || y<262){
            assert(h.input(point(2,x,y))==point(2,x,y));
            assert(h.input(point(1,x,y))==point(1,x,y));
        }else if(x>779 || y>463){
            assert(h.input(point(2,x,y))==0);
            assert(h.input(point(1,x,y))==0);
        }
    }
    std::puts("PASS 27000 group round trips, all exterior taps and margin suppression");
    H::Stick stick;
    const H::Bounds base{51,285,241,476};
    stick.add(6,base,{176,824,400,1048},1024,471);
    assert(!stick.valid());
    stick.add(12,{69,307,219,455},{1870,2,2046,176},1024,471);
    assert(stick.valid());
    auto duplicate=stick;
    duplicate.add(18,base,{176,824,400,1048},1024,471);
    assert(!duplicate.valid());
    stick.bounds[1]={69,234,219,382};
    assert(!stick.valid()); // a displaced ring must include its thumb layer
    stick.add(24,{91,253,202,363},{1898,182,2028,312},1024,471);
    assert(stick.valid());
    stick.bounds[2][0]+=20;
    assert(!stick.valid());
    for(int flipped:{0,1}){
        h.reset();h.drawn=true;h.placeStick(base,1024,471);h.finish();
        auto pair=[&](uint64_t a,uint64_t b){return flipped?(a<<32)|b:a|(b<<32);};
        assert(h.input(pair(point(2,162,307),down))==pair(left,original));
        h.finish(); // both anchored contacts outlive a missing batch
        assert(h.input(pair(point(3,162,166),point(3,706,369)))==
                       pair(point(3,140,215),point(3,734,395)));
        assert(h.input(pair(0,point(1,706,369)))==pair(0,point(1,734,395)));
        assert(h.input(pair(point(1,162,166),0))==pair(point(1,140,215),0));
        auto fresh=pair(point(2,162,307),down);
        assert(h.input(fresh)==fresh);
    }
    std::puts("PASS idle and active stick, incomplete group fallback, both fingers and swapped slots");
    for(int width:{853,995,1024})for(unsigned preset:{2u,3u,4u}){
        h.reset();h.preset=preset;
        auto buttons=group(fire);
        h.prepare(buttons,width,471);
        h.drawn=true;h.finish();
        assert(h.input(point(2,642,345))==point(2,734,395));
        assert(h.input(point(1,642,345))==point(1,734,395));
        for(int y=270;y<480;y++)for(int x=570;x<800;x++){
            if(!h.sightButton.contains(x,y))continue;
            assert(!h.fireButton.contains(x,y));
            assert(h.input(point(2,x,y))==point(2,772,462));
            assert(h.input(point(3,642,345))==point(3,772,462));
            assert(h.input(point(1,x,y))==point(1,772,462));
        }
        assert(h.input(point(2,798,475))==point(2,490,225));
        assert(h.input(point(3,748,435))==point(3,440,185));
        assert(h.input(point(1,748,435))==point(1,440,185));
        h.finish();
        assert(h.input(point(2,735,415))==point(2,735,415));
    }
    std::puts("PASS independent sight sizes, disjoint hit areas, drag capture and edge look");
    std::puts("PASS fire/sight grouping, fallback, two pointers, gesture lifetime, reset and inverse");
}
