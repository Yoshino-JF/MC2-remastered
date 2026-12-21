#include "../../native/preview/cadence.h"
#include "../../native/preview/camera_turn.h"
#include "../../native/preview/near_pose.h"
#include "vertex-snapshot.h"
#include <cassert>
#include <cstdio>
#include <limits>

static void testSnapshots(){
    VertexSnapshot v;
    std::array<uint8_t,256> src{};
    for(size_t i=0;i<src.size();++i)src[i]=uint8_t(i);
    unsigned copies=0;
    auto read=[&](uint32_t a,size_t n){
        assert(a+n<=src.size());++copies;return src.data()+a;
    };
    std::array<VertexSnapshot::Slice,32> spans{};
    std::array<size_t,32> offsets{};
    spans[0]={12,24,0};spans[1]={4,16,1};spans[2]={13,2,2};
    spans[3]={81,8,3};spans[4]={36,4,4};
    assert(v.append(spans,5,256,read,offsets));
    assert(copies==2 && v.used==45);
    for(auto s:spans)if(s.length){
        assert(offsets[s.id]%4==s.address%4);
        assert(!std::memcmp(v.bytes.data()+offsets[s.id],src.data()+s.address,s.length));
    }
    const size_t first=offsets[0];
    src[12]=99;
    spans[0]={12,24,0};
    assert(!v.append(spans,1,71,read,offsets) && copies==2);
    assert(v.append(spans,1,72,read,offsets) && copies==3);
    assert(v.bytes[first]==12 && v.bytes[offsets[0]]==99);
    assert(!v.append(spans,33,256,read,offsets));
    v.used=0;
    spans[0]={0,VertexSnapshot::limit+1,0};
    assert(!v.append(spans,1,VertexSnapshot::limit,read,offsets) && copies==3);
    std::puts("PASS vertex overlap, alignment, immutable snapshots and byte budget");
}

static void testMotion(){
    using namespace motion;
    Matrix a{};
    a[0]=a[5]=a[10]=a[11]=1;
    assert(compare(a,a)==Match::Still);
    Matrix b=a;b[12]+=4;
    assert(compare(a,b)==Match::Blend);
    b=a;b[0]=1.1f;
    assert(compare(a,b)==Match::Cut);
    b=a;b[11]=-1;
    assert(compare(a,b)==Match::Cut);
    b=a;b[12]=160;
    assert(compare(a,b)==Match::Cut);
    b=a;b[12]=std::numeric_limits<float>::quiet_NaN();
    assert(compare(a,b)==Match::Ignore);
    b=a;b[11]=0;b[15]=1;
    assert(compare(a,b)==Match::Ignore);
    Votes votes;
    for(unsigned i=0;i<3;++i)votes.observe(Match::Still);
    votes.observe(Match::Ignore);
    votes.observe(Match::Cut);
    assert(!votes.discontinuity(6,6));
    votes.observe(Match::Cut);votes.observe(Match::Cut);
    assert(votes.discontinuity(6,6));
    assert(Votes{}.discontinuity(8,8));
    assert(!Votes{}.discontinuity(0,8));
}
static void testTurns(){
    using namespace motion;
    auto yaw=[](float degrees){
        float radians=degrees*0.01745329252f,s=std::sin(radians),c=std::cos(radians);
        Matrix m{};
        m[0]=1.25f*c;m[8]=1.25f*s;m[5]=2.1f;
        m[3]=-s;m[11]=c;
        m[12]=4000*s;m[15]=3200*c;
        for(int k=0;k<16;k+=4)m[k+2]=1.002f*m[k+3];
        m[14]-=2;
        return m;
    };
    Matrix a=yaw(0),b=yaw(14);
    assert(compare(a,b)==Match::Cut);
    Turn turn;
    for(float degrees:{-14.f,14.f}){
        auto end=yaw(degrees);
        assert(turn.between(a,end));
        assert(turn.interpolate(a,end,0)==a && turn.interpolate(a,end,1)==end);
        for(float t:{1.f/3,0.5f,2.f/3}){
            auto expected=yaw(degrees*t),actual=turn.interpolate(a,end,t);
            for(int i=0;i<16;i++)assert(std::abs(actual[i]-expected[i])<(i<12?0.0001f:0.002f));
        }
    }
    TurnAgreement group;
    for(int i=0;i<5;i++)group.add(turn);
    assert(!group.accepts(5,5));
    group.add(turn);
    assert(group.accepts(12,12) && !group.accepts(13,6) && !group.accepts(6,13));
    assert(!group.acceptsShake(6,6)); // 14 degree jumps still require a swipe
    TurnAgreement walk;
    assert(turn.between(a,yaw(4)));
    for(int i=0;i<6;i++)walk.add(turn);
    assert(walk.acceptsShake(8,8) && !walk.acceptsShake(9,8));
    assert(turn.between(a,yaw(4.2f)));
    walk.add(turn);
    assert(!walk.acceptsShake(7,7)); // similar, but not a coherent camera
    assert(turn.between(a,yaw(-14)));
    group.add(turn);
    assert(!group.accepts(7,7));
    assert(!turn.between(a,a) && !turn.between(a,yaw(30)));
    Matrix m=b;m[12]+=1.25f;assert(turn.between(a,m));
    m[12]+=6;assert(!turn.between(a,m));
    m=b;m[5]*=1.1f;assert(!turn.between(a,m));
    m=b;m[5]*=-1;assert(!turn.between(a,m));
    m=b;m[4]+=0.01f;assert(!turn.between(a,m));
    m=b;m[14]+=1;assert(!turn.between(a,m));
    m=b;m[10]+=0.1f;assert(!turn.between(a,m));
    m=b;m[12]=std::numeric_limits<float>::quiet_NaN();assert(!turn.between(a,m));
    for(int shift:{0,32}){
        Drag drag;
        auto stick=[&](unsigned action,unsigned x,unsigned y){
            drag.sample(uint64_t((action<<20)|(x<<10)|y)<<shift);
            return drag.walking();
        };
        assert(!stick(2,140,340) && !stick(3,145,337) && stick(3,140,215));
        drag.sample(0);
        assert(drag.walking() && !drag.moving);
        assert(!stick(3,141,340) && !stick(1,141,340));
        assert(!stick(2,500,340) && !stick(3,160,320) && !stick(1,160,320));
        assert(!stick(2,140,340) && stick(3,140,300) && !stick(1,140,300));
        auto feed=[&](unsigned action,unsigned x){
            drag.sample(uint64_t((action<<20)|(x<<10)|100)<<shift);
            return drag.moving;
        };
        assert(!feed(3,5) && !feed(3,10));
        assert(!feed(2,10) && !feed(3,20) && feed(3,30));
        assert(!feed(3,30) && !feed(3,40) && feed(3,50));
        drag.sample(0);
        assert(!drag.moving && !feed(3,60) && feed(3,70));
        assert(!feed(1,70) && !feed(3,80) && !feed(3,90));
    }
    std::puts("PASS swipe gates, camera arcs, competing motion, zoom and teleport guards");
}
static void testShake(){
    using namespace motion;
    NearPose pose;
    NearPose::Identity key{123,44,99,6};
    Cadence cadence(90);
    Matrix m{};
    Vec before{};
    std::array<float,12> vertices{};
    auto* src=reinterpret_cast<const uint8_t*>(vertices.data());
    for(int tick=0;tick<120;tick++){
        // A translating, oscillating camera and independently moving gun.
        float angle=0.085f*std::sin(float(tick)*1.7f);
        float s=std::sin(angle),c=std::cos(angle);
        m[0]=1.6f*c;m[8]=1.6f*s;m[5]=2.7f;m[3]=-s;m[11]=c;
        m[12]=1.6f*std::sin(float(tick)*1.25f);
        m[13]=2.7f*std::cos(float(tick)*1.4f);m[15]=1200.f;
        for(int i=0;i<16;i+=4)m[i+2]=1.002f*m[i+3];
        m[14]-=2;
        CameraBasis cam;assert(cam.extract(m));
        Vec now{std::sin(float(tick)*1.4f),0.4f*std::cos(float(tick)),18.f};
        for(int i=0;i<3;i++){
            float pos=0;
            for(int j=0;j<3;j++)pos+=(now[j]-cam.offset[j])*cam.basis[j][i];
            vertices[i]=vertices[i+6]=pos;
        }
        auto original=vertices;
        auto alpha=cadence.advance().views[0].alpha();
        bool mixed=pose.sample(key,m,src,2,alpha);
        assert(mixed==(tick>0) && vertices==original);
        if(mixed){
            auto actual=NearPose::cameraPoint(cam,pose.output[0]);
            for(int j=0;j<3;j++)assert(std::abs(actual[j]-std::lerp(before[j],now[j],alpha))<0.001f);
        }
        before=now;
    }
    key.target=1;
    assert(!pose.sample(key,m,src,2,.5f)); // no blending across render targets
    assert(pose.sample(key,m,src,2,.5f));
    key.target=0;
    assert(!pose.sample(key,m,src,2,.5f));
    assert(pose.sample(key,m,src,2,.5f));
    key.indices++;
    assert(!pose.sample(key,m,src,2,.5f));
    m[0]*=1.3f;m[8]*=1.3f;
    assert(!pose.sample(key,m,src,2,.5f));
    vertices[0]+=200.f;
    assert(!pose.sample(key,m,src,2,.5f));
    assert(!pose.sample(key,m,src,2049,.5f));
    std::puts("PASS 120 shake ticks, fractional gun positions, original vertices, mesh/zoom/jump guards");
}
int main(){
    testShake();
    testTurns();
    testSnapshots();
    testMotion();
    assert(Cadence(0).hz==60 && Cadence(120).hz==60);
    for(unsigned rate=60;rate<=90;++rate){
        Cadence c(rate);uint64_t prev=0;
        for(unsigned tick=1;tick<=3600*60;++tick){
            auto batch=c.advance();
            assert(batch.count>=1 && batch.count<=2);
            for(unsigned i=0;i<batch.count;i++){
                auto v=batch.views[i];
                assert(v.weight>0 && v.weight<=rate);
                assert((tick-1)*rate+v.weight==v.number*60);
                assert(v.timeNs>prev && v.timeNs-prev>=1000000000ull/rate && v.timeNs-prev<=(1000000000ull+rate-1)/rate);
                prev=v.timeNs;
            }
            if(tick%60==0)assert(prev==uint64_t(tick/60)*1000000000ull);
        }
        assert(c.presented==rate*3600);
    }
    Cadence c(90);
    auto a=c.advance(),b=c.advance();
    assert(a.count==1 && a.views[0].weight==60);
    assert(b.count==2 && b.views[0].weight==30 && b.views[1].weight==90);
    Cadence odd(89);
    odd.advance();odd.advance();
    auto pair=odd.advance();
    assert(pair.count==2 && pair.views[0].weight==2 && pair.views[1].weight==62);
    std::puts("PASS camera motion, cut votes, invalid transforms and dual fractional slots");
    std::puts("PASS 60 Hz simulation, 60..90 Hz presentation, one simulated hour each, zero accumulated drift");
}
