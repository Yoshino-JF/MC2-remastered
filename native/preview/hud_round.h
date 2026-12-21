#pragma once
#include "hud_editor.h"
#include <cstring>
#include <vector>

// Validated atlas batches only. Preserve the original icon, color and UVs.
// Sample the unadorned interior of each old backplate for a circular fan.
struct RoundHud {
    using E=HudEditor;
    using Box=std::array<float,4>;
    struct Part {int first=-1;Box bounds{};};
    struct Set {
        std::array<Part,6> parts{};
        struct Range {int first=-1,end=-1;Box bounds{};};
        std::array<Range,E::count> controls{};
        int open=-1;
        void add(int j,const Box& xy,const Box& uv){
            int id=-1;
            if(uv==Box{176,824,400,1048})id=E::stick;
            if(uv==Box{222,24,548,84})id=E::weapon;
            if(uv==Box{210,4,370,86})id=E::grenade;
            if(uv==Box{22,598,162,734} || uv==Box{24,748,164,884})id=E::fire;
            if(uv==Box{216,20,356,86})id=E::pause;
            if(id>=0){
                controls[id]={j,j+6,xy};open=id;
            }else if(open>=0){
                auto& r=controls[open];
                auto& b=r.bounds;
                bool adjacent=xy[0]>=b[0]-32 && xy[2]<=b[2]+32 && xy[1]>=b[1]-24 && xy[3]<=b[3]+24;
                if(open==E::stick)adjacent=uv==Box{1870,2,2046,176} || uv==Box{1898,182,2028,312};
                if(open==E::pause)adjacent=uv==Box{518,20,548,86} || uv==Box{4,1436,108,1542};
                if(open==E::fire || uv==Box{544,1530,684,1596} || uv==Box{34,1690,36,1692} ||
                   uv==Box{210,20,374,86} || uv==Box{212,4,374,86})adjacent=false;
                if(adjacent)r.end=j+6;else open=-1;
            }
            int k=-1;
            if(uv==Box{210,20,374,86})k=0;
            if(uv==Box{518,20,548,86})k=1;
            if(uv==Box{232,1766,300,1834} || uv==Box{240,1836,304,1888})k=2;
            if(uv==Box{212,4,374,86})k=3;
            if(uv==Box{518,4,548,86})k=4;
            if(uv==Box{132,1048,218,1136})k=5;
            if(k<0)return;
            // The pause and music controls share the same end cap. Keep only
            // consecutive plate/cap/icon triples, regardless of draw order.
            if(k%3 && (parts[k-1].first<0 || parts[k-1].first+6!=j))return;
            parts[k]={j,xy};
        }
        bool valid(int k)const{
            auto p=parts.data()+k*3;
            if(p[0].first<0 || p[1].first!=p[0].first+6 || p[2].first!=p[1].first+6)return false;
            const auto& b=p[2].bounds;
            return b[2]-b[0]>=35 && b[2]-b[0]<=64 && b[3]-b[1]>=32 && b[3]-b[1]<=64;
        }
    };
    struct Vertex {float x,y,z,u,v;uint32_t color;};
    static_assert(sizeof(Vertex)==24);
    std::vector<Vertex> batch;
    static const auto& unit(){
        static const auto points=[]{
            std::array<std::array<float,2>,41> a{};
            for(int i=0;i<40;i++)a[i]={std::cos(i*0.15707963268f),std::sin(i*0.15707963268f)};
            a[40]=a[0];return a;
        }();
        return points;
    }
    void button(HudEditor& edit,int k,const Box& b,int w,int h,const uint8_t* source){
        float factor=edit.sizes[k]*0.01f;
        float radius=(k==HudEditor::sight?30.f:28.f)*factor;
        float gx=(b[0]+b[2])*0.5f,gy=(b[1]+b[3])*0.5f;
        float x=std::clamp(gx,radius+2,w-radius-2),y=std::clamp(gy,radius+2,h-radius-2);
        // The stock sight is closer to Fire than the combined radii. Move
        // just this stock anchor inwards. Leave custom layouts alone.
        if(k==HudEditor::sight && std::abs(gx-w*.969f)<3 && std::abs(gy-h*.954f)<3 && w>=320)
            x=w*.925f-116.f;
        float sx=799.f/(w-1),sy=479.f/(h-1);
        edit.pending[k]={x*sx,y*sy,radius*sx,radius*sy,int(gx*sx+.5f),int(gy*sy+.5f)};
        Vertex v;
        std::memcpy(&v,source,sizeof(v));
        v.u=300.f/2048;v.v=48.f/2048;
        auto emit=[&](float dx,float dy){v.x=x+dx*radius;v.y=y+dy*radius;batch.push_back(v);};
        auto& steps=unit();
        for(int i=0;i<40;i++){
            emit(0,0);emit(steps[i+1][0],steps[i+1][1]);emit(steps[i][0],steps[i][1]);
        }
        // The white reticle is left and slightly below the atlas quad's center.
        // Correct the artwork in logical units, keeping the disc and input fixed.
        const bool sight=k==HudEditor::sight;
        const float iconX=x+(sight?2.25f*factor:0.f);
        const float iconY=y-(sight?.65f*factor:0.f);
        const float scale=factor*(sight?1.36f:.88f);
        for(int i=12;i<18;i++){
            std::memcpy(&v,source+i*24,sizeof(v));
            v.x=iconX+(v.x-gx)*scale;v.y=iconY+(v.y-gy)*scale;
            batch.push_back(v);
        }
    }
    void group(E& edit,int k,const Set::Range& r,int w,int h,const uint8_t* src){
        auto& b=r.bounds;
        float gx=(b[0]+b[2])*.5f,gy=(b[1]+b[3])*.5f;
        float factor=edit.sizes[k]*.01f;
        float rx=(b[2]-b[0])*.5f*factor,ry=(b[3]-b[1])*.5f*factor;
        float x=std::clamp(gx,std::min(w*.5f,rx+2),std::max(w*.5f,w-rx-2));
        float y=std::clamp(gy,std::min(h*.5f,ry+2),std::max(h*.5f,h-ry-2));
        // Keep the fixed music control accessible under the stock pause anchor.
        if(k==E::pause && gx<60 && gy<40)x=std::max(x,rx+58);
        float sx=799.f/(w-1),sy=479.f/(h-1);
        edit.pending[k]={x*sx,y*sy,rx*sx,ry*sy,int(gx*sx+.5f),int(gy*sy+.5f)};
        for(int j=r.first;j<r.end;j++){
            Vertex v;std::memcpy(&v,src+24*j,sizeof(v));
            v.x=x+(v.x-gx)*factor;v.y=y+(v.y-gy)*factor;
            batch.push_back(v);
        }
    }
    #include "hud_slider.inc"
    template<class State,class Streams> bool draw(State& gl,Streams& streams,HudEditor& edit,
            const Set& set,int pos,int uv,const uint8_t* src,const uint32_t* a){
        bool ok[]={set.valid(0),set.valid(1)};
        if(!ok[0] && !ok[1] && set.controls[E::fire].first<0 && set.controls[E::stick].first<0)return false;
        auto base=gl.attribs[pos].offset;
        if(gl.attribs[uv].offset!=base+12 || gl.logicalW<160 || gl.logicalH<160)return false;
        int color=-1;
        for(int i=0;i<32;i++){
            const auto& attr=gl.attribs[i];
            if(!attr.enabled || i==pos || i==uv)continue;
            if(color>=0 || !attr.client || attr.step!=24 || attr.offset!=base+20 ||
               streams[i].type!=GL_UNSIGNED_BYTE || streams[i].n!=4)return false;
            color=i;
        }
        const auto* data=gl.ptr(base,uint64_t(a[1]+a[2])*24);
        if(data!=src)return false;
        batch.clear();batch.reserve(a[2]+216);
        for(unsigned j=a[1];j<a[1]+a[2];){
            bool handled=false;
            for(int id=E::weapon;id<E::count;++id){
                const auto& r=set.controls[id];
                if(int(j)!=r.first || (id!=E::fire && r.end-r.first<12))continue;
                group(edit,id,r,gl.logicalW,gl.logicalH,src);
                j=r.end;handled=true;break;
            }
            if(handled)continue;
            int k=ok[0] && int(j)==set.parts[0].first?0:ok[1] && int(j)==set.parts[3].first?1:-1;
            if(k<0){
                auto n=batch.size();batch.resize(n+6);
                std::memcpy(&batch[n],src+j*24,144);j+=6;
            }else{
                button(edit,k,set.parts[3*k+2].bounds,gl.logicalW,gl.logicalH,src+j*24);j+=18;
            }
        }
        if(edit.editing && ok[1])slider(edit,gl.logicalW,gl.logicalH,batch.front().z);
        auto bind=[&](const uint8_t* p){
            glVertexAttribPointer(pos,3,GL_FLOAT,GL_FALSE,24,p);
            glVertexAttribPointer(uv,2,GL_FLOAT,GL_FALSE,24,p+12);
            if(color>=0)glVertexAttribPointer(color,4,GL_UNSIGNED_BYTE,streams[color].norm,24,p+20);
        };
        bind(reinterpret_cast<const uint8_t*>(batch.data()));
        glDrawArrays(GL_TRIANGLES,0,int(batch.size()));
        bind(src);return true;
    }
};
