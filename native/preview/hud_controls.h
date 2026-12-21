#pragma once
#include "hud_layout.h"
#include "hud_bindings.h"
#include "texture_pack.h"
#include "hud_round.h"

// Per-session controls. No frame readback, guest writes, environment switches
// or desktop buffer mirrors. Only a validated client-side draw is substituted.
struct HudControls {
    struct Stream { unsigned buffer,type,n,norm; };
    std::array<Stream,32> streams{};
    unsigned stickParts=0,fireDraws=0,stickDraws=0,firePressed=0;
    HudLayout layout;
    RoundHud roundHud;
#ifdef RD_WINDOW_INPUT_STATS
    unsigned mappedDown=0,mappedMove=0,mappedUp=0,suppressed=0;
    unsigned downFrom=0,downTo=0,releaseTo=0;
    void record(uint64_t raw,uint64_t sent){
        for(unsigned k=0;k<2;k++,raw>>=32,sent>>=32){
            const uint32_t from=uint32_t(raw),to=uint32_t(sent);
            if(from==to)continue;
            if(!to){++suppressed;continue;}
            switch(from>>20){
                case 2: ++mappedDown;downFrom=from&0xfffff;downTo=to&0xfffff;break;
                case 3: ++mappedMove;break;
                case 1: ++mappedUp;releaseTo=to&0xfffff;break;
            }
        }
    }
#endif
    HudBindings bindings;
    unsigned candidates=0,matched=0,lookups=0,updates=0,hints=0,hashes=0,transforms=0;
    uint64_t hashedBytes=0;
    void replace(const TexturePack& textures,bool match){
        auto id=bindings.bound(textures.activeUnit()-GL_TEXTURE0,textures.bound2DZero());
        bindings.replace(id,match);
        ++updates;
    }
    bool possibleAtlas(const uint8_t* data,unsigned row){
        ++hints;hashedBytes+=1024;
        return texelFingerprint(data,64,16,row*128)==HudBindings::atlasHint;
    }
    void identify(const TexturePack& textures,uint64_t key,uint64_t bytes){
        ++hashes;hashedBytes+=bytes;
        replace(textures,key==HudBindings::atlas);
    }
    std::vector<std::array<float,3>> scratch;
    template<class State> bool drawGroup(State& gl,const uint32_t* a){
        if(!layout.enabled || gl.framebuffer || gl.array || a[0]!=GL_TRIANGLES ||
           a[1]>4096 || a[2]<12 || a[2]>6144 || a[2]%6)return false;
        ++candidates;
        const bool eligible=bindings.matches(gl.textures.bound2DZero());
        if(!eligible || !bindings.current)return false;
        ++matched;
        const auto [pos,uv]=bindings.resolve([&](unsigned program,const char* name){
            ++lookups;
            return glGetAttribLocation(program,name);
        });
        auto valid=[&](GLint k,unsigned n){
            return k>=0 && k<32 && gl.attribs[k].enabled && gl.attribs[k].client &&
                streams[k].type==GL_FLOAT && !streams[k].norm && streams[k].n==n && gl.attribs[k].step==24;
        };
        if(!valid(pos,3) || !valid(uv,2))return false;
        auto src=gl.ptr(gl.attribs[pos].offset,uint64_t(a[1]+a[2]-1)*24+12);
        auto tc=gl.ptr(gl.attribs[uv].offset,uint64_t(a[1]+a[2]-1)*24+8);
        HudLayout::Group group;
        HudLayout::Stick stick;
        RoundHud::Set parts;
        scratch.resize(a[1]+a[2]);
        for(unsigned j=a[1];j<a[1]+a[2];j+=6){
            HudLayout::Bounds xy{1e7f,1e7f,-1e7f,-1e7f},st=xy;
            for(unsigned v=j;v<j+6;v++){
                float texel[2];
                std::memcpy(scratch[v].data(),src+24*v,12);
                std::memcpy(texel,tc+24*v,8);
                for(int d=0;d<2;d++){
                    float p=scratch[v][d],t=texel[d]*2048;
                    if(!(p>=-1e6f && p<=1e6f && t>=-1e6f && t<=1e6f))return false;
                    xy[d]=std::min(xy[d],p);xy[d+2]=std::max(xy[d+2],p);
                    st[d]=std::min(st[d],t);st[d+2]=std::max(st[d+2],t);
                }
            }
            if(layout.preset==5){parts.add(j,xy,st);continue;}
            group.add(j,xy,st,gl.logicalW,gl.logicalH);
            stick.add(j,xy,st,gl.logicalW,gl.logicalH);
        }
        if(layout.preset==5){
            if(!roundHud.draw(gl,streams,layout.editor,parts,pos,uv,src,a))return false;
            layout.drawn=true;
            ++transforms;
            return true;
        }
        bool right=group.valid(),left=stick.valid();
        if(!right && !left)return false;
        ++transforms;
        if(right){
            if(layout.separate())layout.prepare(group,gl.logicalW,gl.logicalH);
            if(group.pressed)++firePressed;
            for(int k=0;k<4;k++)for(int v=group.starts[k];v<group.starts[k]+6;v++){
                scratch[v][0]=layout.projectPart(group,k,scratch[v][0],0,gl.logicalW);
                scratch[v][1]=layout.projectPart(group,k,scratch[v][1],1,gl.logicalH);
            }
        }
        if(left)for(int first:stick.starts)if(first>=0)for(int v=first;v<first+6;v++){
            scratch[v][0]=HudLayout::stickX(scratch[v][0],gl.logicalW);
            scratch[v][1]=HudLayout::project(scratch[v][1],1,gl.logicalH);
        }
        // Replace the position stream for one submission only. UVs, depth,
        // colors and all unrelated positions still come from the original draw.
        glVertexAttribPointer(pos,3,GL_FLOAT,GL_FALSE,sizeof(scratch[0]),scratch.data());
        glDrawArrays(a[0],a[1],a[2]);
        glVertexAttribPointer(pos,3,GL_FLOAT,GL_FALSE,24,src);
        if(right){
            layout.drawn=true;
            ++fireDraws;
        }
        if(left){
            layout.placeStick(stick.bounds[0],gl.logicalW,gl.logicalH);
            ++stickDraws;stickParts=stick.starts[2]<0?2:3;
        }
        return true;
    }
};
