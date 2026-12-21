#pragma once
#include "hud_editor.h"
#include <algorithm>
#include <array>
#include <cstdint>

// The 800x480 input grid includes both endpoints.
// Keep the fire/sight overlap intact by transforming their whole group.
struct HudLayout {
    using Bounds=std::array<float,4>;
    using Slots=std::array<int,4>;
    static constexpr int last[2]={799,479}, inset[2]={20,16};
    static constexpr int minPoint[2]={650,300};
    static constexpr float scale=9.f/8;
    bool enabled=false, visible=false, drawn=false;
    enum class Route { original, group, margin, stick, fire, sight, look };
    std::array<Route,2> capture{};
    unsigned preset=1;
    bool separate()const{return preset>=2 && preset<=4;}
    float sightScale()const{return 1.25f+0.25f*(preset-2);}
    static constexpr int fireX=642,fireY=345,sightX=735,sightY=415;
    struct Disc {
        int x=0,y=0;
        float rx=0,ry=0;
        bool contains(int a,int b)const{
            if(rx<=0 || ry<=0)return false;
            float dx=(a-x)/rx,dy=(b-y)/ry;
            return dx*dx+dy*dy<=1.f;
        }
    };
    Disc fireButton{},sightButton{};
    std::array<std::array<int,2>,2> origin{};
    static float project(float value,int axis,int extent){
        float edge=float(extent-1);
        return edge-(edge-value)*scale-inset[axis]*edge/last[axis];
    }
    static int inverse(int value,int axis){
        int distance=last[axis]-inset[axis]-value;
        return std::clamp(last[axis]-(distance*8+4)/9,0,last[axis]);
    }
    static int part(const Bounds& uv){
        if(uv==Bounds{22,598,162,734} || uv==Bounds{24,748,164,884})return 0;
        if(uv==Bounds{132,1048,218,1136})return 1;
        if(uv==Bounds{212,4,374,86})return 2;
        if(uv==Bounds{518,4,548,86})return 3;
        return -1;
    }
    struct Group {
        Slots starts{-1,-1,-1,-1};
        std::array<Bounds,2> boxes{};
        bool pressed=false;
        bool ambiguous=false;
        void add(int first,const Bounds& xy,const Bounds& uv,int w,int h){
            int k=part(uv);
            if(k<0)return;
            constexpr int widths[]={105,61,113,21}, heights[]={102,61,58,58};
            float dx=xy[2]-xy[0]-widths[k],dy=xy[3]-xy[1]-heights[k];
            if(starts[k]>=0 || !(dx>=-1 && dx<=1 && dy>=-1 && dy<=1 &&
                xy[0]>=w-155 && xy[1]>=h-150 && xy[2]<=w+55 && xy[3]<=h+14)){
                ambiguous=true;
                return;
            }
            starts[k]=first;
            if(k<2)boxes[k]=xy;
            if(k==0)pressed=uv[0]==24;
        }
        bool valid()const{return !ambiguous && std::find(starts.begin(),starts.end(),-1)==starts.end();}
    };
    void prepare(const Group& g,int w,int h){
        auto disc=[&](const Bounds& b,int x,int y,float factor){
            return Disc{x,y,(b[2]-b[0])*.5f*factor*799/(w-1),
                            (b[3]-b[1])*.5f*factor*479/(h-1)};
        };
        fireButton=disc(g.boxes[0],fireX,fireY,scale);
        sightButton=disc(g.boxes[1],sightX,sightY,sightScale());
    }
    float projectPart(const Group& g,int k,float p,int axis,int extent)const{
        if(!separate())return project(p,axis,extent);
        // The two background pieces follow the sight and keep their shared edge.
        const auto& b=g.boxes[k==0?0:1];
        float center=(b[axis]+b[axis+2])*.5f;
        int grid=k==0?(axis?fireY:fireX):(axis?sightY:sightX);
        return float(grid)*(extent-1)/last[axis]+(p-center)*(k==0?scale:sightScale());
    }
    // The stick is idle with just two quads. Its third layer appears on
    // DOWN and follows the movable ring, not the stationary base.
    struct Stick {
        std::array<int,3> starts{-1,-1,-1};
        std::array<Bounds,3> bounds{};
        bool ambiguous=false;
        void add(int first,const Bounds& xy,const Bounds& uv,int w,int h){
            int k=uv==Bounds{176,824,400,1048}?0:
                uv==Bounds{1870,2,2046,176}?1:uv==Bounds{1898,182,2028,312}?2:-1;
            if(k<0)return;
            constexpr int widths[]={190,150,111}, heights[]={190,148,111};
            float dx=xy[2]-xy[0]-widths[k],dy=xy[3]-xy[1]-heights[k];
            if(starts[k]>=0 || !(dx>=-1 && dx<=1 && dy>=-1 && dy<=1 &&
                xy[0]>=-30 && xy[1]>=h-270 && xy[2]<w/2 && xy[3]<=h+80)){
                ambiguous=true;
                return;
            }
            starts[k]=first;
            bounds[k]=xy;
        }
        bool valid()const{
            if(ambiguous || starts[0]<0 || starts[1]<0)return false;
            for(int d=0;d<2;d++){
                auto twice=[&](int k){return bounds[k][d]+bounds[k][d+2];};
                float offset=twice(1)-twice(0);
                float limit=starts[2]<0?8.f:160.f;
                if(offset < -limit || offset > limit)return false;
                if(starts[2]>=0){
                    float delta=twice(2)-twice(1);
                    if(delta < -8 || delta > 8)return false;
                }
            }
            return true;
        }
    };
    static float stickX(float x,int w){return x*scale+4.f*(w-1)/799;}
    struct Region {
        Bounds box{};
        bool contains(int x,int y)const{
            return box[2]>box[0] && x>=box[0] && x<=box[2] && y>=box[1] && y<=box[3];
        }
    };
    Region stickArea{},nextStick{};
    void placeStick(const Bounds& base,int w,int h){
        auto x=[&](float p){return int(stickX(p,w)*799/(w-1)+0.5f);};
        auto y=[&](float p){return int(project(p,1,h)*479/(h-1)+0.5f);};
        nextStick.box={float(x(base[0])),float(y(base[1])),float(x(base[2])),float(y(base[3]))};
    }
    void finish(){
        visible=enabled && drawn;drawn=false;
        if(preset==5)editor.finish(visible);
        stickArea=enabled?nextStick:Region{};nextStick={};
    }
    HudEditor editor;
    void reset(){visible=drawn=false;capture={};stickArea=nextStick={};editor.reset();}
    uint64_t input(uint64_t packet){
        if(!enabled || !packet)return packet;
        if(preset==5)return editor.input(packet);
        uint64_t result=0;
        for(unsigned slot=0;slot<2;++slot){
            uint32_t ev=uint32_t(packet>>(32*slot));
            int action=ev>>20,x=(ev>>10)&1023,y=ev&1023;
            auto& route=capture[slot];
            if(action==2){
                route=Route::original;
                if(stickArea.contains(x,y))route=Route::stick;
                if(visible && separate()){
                    origin[slot]={x,y};
                    if(sightButton.contains(x,y))route=Route::sight;
                    else if(fireButton.contains(x,y))route=Route::fire;
                    else if(x>=650 && y>=300)route=Route::look;
                }else if(visible && x>=int(project(minPoint[0],0,800)+0.5f) &&
                   y>=int(project(minPoint[1],1,480)+0.5f) && x<=799 && y<=479){
                    route=x>last[0]-inset[0] || y>last[1]-inset[1]?Route::margin:Route::group;
                }
            }
            if(action>=1 && action<=3 && x<=799 && y<=479){
                if(route==Route::margin)ev=0;
                // A press anywhere inside the icon starts at a tested guest point.
                // Preserve relative motion while firing or turning in the old hitbox.
                if(route==Route::fire || route==Route::look || route==Route::sight){
                    int a=772,b=462;
                    if(route!=Route::sight){
                        a=(route==Route::fire?734:490)+x-origin[slot][0];
                        b=(route==Route::fire?395:225)+y-origin[slot][1];
                    }
                    ev=(ev&~0xfffffu)|(unsigned(std::clamp(a,0,799))<<10)|unsigned(std::clamp(b,0,479));
                }
                if(route==Route::stick)ev=(ev&~0xfffffu)|
                    (unsigned(std::clamp(((x-4)*8+4)/9,0,799))<<10)|unsigned(inverse(y,1));
                if(route==Route::group)ev=(ev&~0xfffffu)|(unsigned(inverse(x,0))<<10)|unsigned(inverse(y,1));
            }
            if(action==1)route=Route::original;
            result|=uint64_t(ev)<<(32*slot);
        }
        return result;
    }
};
