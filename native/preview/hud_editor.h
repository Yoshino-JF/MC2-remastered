#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Guest drag positions live in CustomHud0.bin. Host sizes occupy one byte per control.
struct HudEditor {
    enum Button { crouch, sight, weapon, grenade, stick, fire, pause, count };
    using Sizes=std::array<int,count>;
    static constexpr Sizes defaults{125,125,125,125,125,125,125};
    static constexpr int left=286,right=526,top=112,bottom=366;
    Sizes sizes=defaults, saved=defaults;
    struct Target {
        float x=0,y=0,rx=0,ry=0;
        int gx=0,gy=0;
        float distance(float px,float py,bool rect)const{
            if(rx<=0 || ry<=0)return 10;
            float dx=(px-x)/rx,dy=(py-y)/ry;
            return rect?std::max(dx*dx,dy*dy):dx*dx+dy*dy;
        }
        uint64_t bounds()const{
            if(rx<=0 || ry<=0)return 0;
            auto unit=[](float v){return uint64_t(std::clamp(int(v+.5f),0,1023));};
            return unit(x-rx)|(unit(y-ry)<<10)|(unit(x+rx)<<20)|(unit(y+ry)<<30);
        }
    };
    std::array<Target,count> targets{},pending{};
    struct Contact {
        int button=-1,startX=0,startY=0,dx=0,dy=0,dragX=0,dragY=0;
        float gain=1;
        bool panel=false,slide=false;
    };
    std::array<Contact,2> fingers{};
    bool editing=false,menu=false,accept=false,changed=false;
    int selected=sight,barY=top;
    uint64_t packed()const{
        uint64_t value=0;
        for(int k=0;k<count;k++)value|=uint64_t(sizes[k])<<(k*8);
        return value;
    }
    void load(uint64_t value){
        for(int k=0;k<count;k++){
            int n=(value>>(k*8))&255;
            if(n>=80 && n<=200)sizes[k]=saved[k]=n;
        }
    }
    void finish(bool hud){
        targets=pending;pending={};
        // Reset and Accept use a different strip while pressed.
        bool on=hud && (menu || editing);
        menu=false;
        if(editing && !on){
            if(accept){changed=sizes!=saved;saved=sizes;}
            else sizes=saved;
            accept=false;
        }
        if(!editing && on){selected=sight;barY=top;}
        editing=on;
        if(editing && !fingers[0].panel && !fingers[1].panel){
            // Move the bar out of the way of a dragged control.
            const auto& t=targets[selected];
            if(t.x+t.rx>235 && t.x-t.rx<609 && std::abs(t.y-barY)<t.ry+30)
                barY=t.y<240?bottom:top;
        }
    }
    void reset(){
        targets={};pending={};fingers={};
        editing=menu=accept=false;sizes=saved;
    }
    static uint32_t point(int action,int x,int y){
        return (unsigned(action)<<20)|(unsigned(std::clamp(x,0,799))<<10)|unsigned(std::clamp(y,0,479));
    }
    uint64_t input(uint64_t packet){
        uint32_t out[2]{uint32_t(packet),uint32_t(packet>>32)};
        for(int i=0;i<2;++i){
            int a=out[i]>>20;
            if(!a)continue;
            auto& f=fingers[i];
            int x=(out[i]>>10)&1023,y=out[i]&1023;
            if(a==2){
                f={};f.startX=x;f.startY=y;
                if(editing && fingers[1-i].panel){
                    f.panel=true;
                }else if(editing && x>=235 && x<=609 && std::abs(y-barY)<=30){
                    f.panel=true;f.button=selected;
                    if(x<left-14)sizes[selected]=std::max(80,sizes[selected]-5);
                    else if(x>right+14)sizes[selected]=std::min(200,sizes[selected]+5);
                    else f.slide=true;
                }else if(editing && x>=311 && x<=535 && y>=169 && y<=302){
                    if(y<235)sizes=defaults;
                    else accept=true;
                }else{
                    float best=1.001f;
                    for(int k=0;k<count;++k){
                        const auto& t=targets[k];
                        float d=t.distance(x,y,k==weapon || k==grenade || k==pause);
                        if(d<best){
                            best=d;f.button=k;
                            f.dx=t.gx-x;f.dy=t.gy-y;
                            f.dragX=int(t.x+.5f)-x;f.dragY=int(t.y+.5f)-y;
                        }
                    }
                    if(f.button>=0){
                        if(editing)selected=f.button;
                        else if(f.button==stick || f.button==weapon || f.button==grenade){
                            f.gain=100.f/sizes[f.button];
                            // Preserve which side of the weapon selector was pressed.
                            if(f.button!=stick){
                                f.dx-=int(std::round(f.dragX*f.gain));
                                f.dy-=int(std::round(f.dragY*f.gain));
                            }
                        }
                    }
                }
            }
            if(f.panel){
                if(editing && f.slide && (a==2 || a==3))
                    sizes[f.button]=80+5*((std::clamp(x,left,right)-left+5)/10);
                out[i]=0;
            }else if(f.button>=0){
                if(editing && a==3 && (std::abs(x-f.startX)>4 || std::abs(y-f.startY)>4)){
                    f.dx=f.dragX;f.dy=f.dragY;
                }
                out[i]=point(a,f.startX+f.dx+int(std::round((x-f.startX)*f.gain)),
                               f.startY+f.dy+int(std::round((y-f.startY)*f.gain)));
            }
            if(a==1)f={};
        }
        return out[0]|(uint64_t(out[1])<<32);
    }
};
