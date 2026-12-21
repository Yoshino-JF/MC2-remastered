#pragma once
#include "motion_guard.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace motion {
// Use the two already-delivered guest slots. A tap, release, held stick or
// one isolated movement is not evidence of an ongoing camera swipe.
struct Drag {
    struct Finger {
        int x=0,y=0;
        bool down=false,moved=false;
        int startX=0,startY=0;
    };
    Finger fingers[2]{};
    bool moving=false;
    // An unmoving thumb can still be holding a displaced movement stick.
    // Use the contact origin, not the current point of a cross-screen swipe.
    bool walking()const{
        for(const auto& f:fingers){
            int dx=f.x-f.startX,dy=f.y-f.startY;
            if(f.down && f.startX<320 && f.startY>=240 && f.x<400 &&
               dx*dx+dy*dy>=16*16)return true;
        }
        return false;
    }
    void sample(uint64_t packet){
        moving=false;
        for(auto& f:fingers){
            unsigned e=uint32_t(packet);packet>>=32;
            int x=(e>>10)&1023,y=e&1023;
            unsigned action=e>>20;
            if(action==0){f.moved=false;continue;}
            int dx=x-f.x,dy=y-f.y;
            bool moved=action==3 && f.down && dx*dx+dy*dy>=4;
            moving|=moved && f.moved;
            f={x,y,action==2 || (action==3 && f.down),moved,
               action==2?x:f.startX,action==2?y:f.startY};
        }
    }
};

using Vec=std::array<float,3>;
inline float dot(Vec a,Vec b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline Vec cross(Vec a,Vec b){
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
inline Vec row(const Matrix& m,int n){return {m[n],m[n+4],m[n+8]};}
struct CameraBasis {
    Vec basis[3],scale,offset;
    float depth,bias;
    bool extract(const Matrix& m){
        if(!perspective(m))return false;
        // Perspective rows X, Y and W carry the scaled camera axes. The
        // depth row must be affine in W for this interpolation to be valid.
        for(int i=0;i<3;i++){
            int r=i==2?3:i;
            scale[i]=std::sqrt(norm2(m,r));
            if(!(scale[i]>0.01f && scale[i]<100.f))return false;
            basis[i]=row(m,r);
            for(auto& f:basis[i])f/=scale[i];
            offset[i]=m[12+r]/scale[i];
            for(int j=0;j<i;j++)if(std::abs(dot(basis[i],basis[j]))>0.0001f)return false;
        }
        depth=dot(row(m,2),basis[2])/scale[2];
        bias=m[14]-depth*m[15];
        if(!std::isfinite(bias))return false;
        for(int k=0;k<12;k+=4)if(std::abs(m[k+2]-depth*m[k+3])>0.0001f)return false;
        return true;
    }
};

struct Turn {
    Vec spin{}; // axis times sine of angle, in camera space
    Vec scale{};
    float depth=0;
    bool between(const Matrix& a,const Matrix& b){
        CameraBasis old,now;
        if(!old.extract(a) || !now.extract(b) || std::abs(old.depth-now.depth)>0.0001f ||
           std::abs(old.bias-now.bias)>0.01f)return false;
        Vec r[3],translation;
        for(int i=0;i<3;i++){
            if(std::abs(old.scale[i]/now.scale[i]-1)>0.0001f)return false;
            for(int j=0;j<3;j++)r[i][j]=dot(now.basis[i],old.basis[j]);
            // Remove the rotated world origin before testing translation.
            translation[i]=now.offset[i]-dot(r[i],old.offset);
        }
        if(!(dot(translation,translation)<=16.f) || dot(cross(r[0],r[1]),r[2])<0.999f)return false;
        float cosine=(r[0][0]+r[1][1]+r[2][2]-1)*0.5f;
        if(cosine<0.951057f || cosine>0.99996f)return false; // roughly 0.5 to 18 degrees
        spin={(r[2][1]-r[1][2])*0.5f,(r[0][2]-r[2][0])*0.5f,(r[1][0]-r[0][1])*0.5f};
        scale=old.scale;depth=old.depth;
        return dot(spin,spin)>0.00001f;
    }
    // Rotate the two endpoints into the intermediate camera basis before
    // interpolating residual displacement. Straight matrix lerp shrinks turns.
    Matrix interpolate(const Matrix& a,const Matrix& b,float t)const{
        if(t<=0)return a;
        if(t>=1)return b;
        float sine=std::sqrt(dot(spin,spin)),theta=std::asin(std::min(1.f,sine));
        Vec axis=spin;
        for(float& f:axis)f/=sine;
        float ca=std::cos(t*theta),sa=std::sin(t*theta);
        float cb=std::cos((t-1)*theta),sb=std::sin((t-1)*theta);
        auto rotate=[&](const Matrix& m,int k,float c,float s){
            Vec v{m[k]/scale[0],m[k+1]/scale[1],m[k+3]/scale[2]};
            Vec ortho=cross(axis,v);
            float parallel=dot(axis,v)*(1-c);
            for(int i=0;i<3;i++)v[i]=c*v[i]+s*ortho[i]+parallel*axis[i];
            return v;
        };
        Matrix out;
        for(int k=0;k<16;k+=4){
            auto x=rotate(a,k,ca,sa),y=rotate(b,k,cb,sb);
            for(int i=0;i<3;i++)out[k+(i==2?3:i)]=std::lerp(x[i],y[i],t)*scale[i];
            out[k+2]=std::lerp(a[k+2],b[k+2],t)+depth*(out[k+3]-std::lerp(a[k+3],b[k+3],t));
        }
        return out;
    }
};

// A rescue requires broad, consistent motion. A single unsafe transform,
// sparse correspondence or a camera cut keeps the original hold decision.
struct TurnAgreement {
    Vec lo{},hi{};
    unsigned n=0;
    void add(const Turn& turn){
        if(!n)lo=hi=turn.spin;
        for(int i=0;i<3;i++){
            lo[i]=std::min(lo[i],turn.spin[i]);
            hi[i]=std::max(hi[i],turn.spin[i]);
        }
        ++n;
    }
    bool accepts(size_t past,size_t now)const{
        if(n<6 || n*2<std::max(past,now))return false;
        for(int i=0;i<3;i++)if(hi[i]-lo[i]>0.006f)return false;
        return true;
    }
    bool acceptsShake(size_t past,size_t now)const{
        if(!accepts(past,now) || 4*n<3*std::max(past,now))return false;
        // With no aim swipe, demand a tightly shared rotation below 6 degrees.
        Vec bound{};
        for(int i=0;i<3;i++){
            if(hi[i]-lo[i]>0.002f)return false;
            bound[i]=std::max(std::abs(lo[i]),std::abs(hi[i]));
        }
        return dot(bound,bound)<0.010926f;
    }
};
}
