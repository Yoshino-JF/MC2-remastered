#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
namespace texture_scale {
struct Axis {
    int p[4];
    float w[4], t;
    Axis(int x,int scale,int side,bool repeat=false){
        const float u=(x+.5f)/scale-.5f;
        const int k=int(std::floor(u));
        t=u-k;
        for(int i=0;i<4;i++)p[i]=repeat?(k+i-1+side)%side:std::clamp(k+i-1,0,side-1);
        w[0]=-.5f*t*(1-t)*(1-t);
        w[1]=1+t*t*(1.5f*t-2.5f);
        w[2]=t*(.5f+t*(2-1.5f*t));
        w[3]=-.5f*t*t*(1-t);
    }
};
// Estimate the edge normal from four gradient samples. Average along the
// tangent only where the samples agree. Preserve corners and woven textures.
template<class Pixel>
inline void directional(Pixel at,float u,float v,float* rgb){
    auto luma=[&](int i,int j){
        auto p=at(i,j);
        return .30f*p[0]+.59f*p[1]+.11f*p[2];
    };
    float xx=0,yy=0,xy=0;
    for(int j=1;j<=2;j++)for(int i=1;i<=2;i++){
        float dx=luma(i+1,j)-luma(i-1,j),dy=luma(i,j+1)-luma(i,j-1);
        float w=(i==1?1-u:u)*(j==1?1-v:v);
        xx+=w*dx*dx;yy+=w*dy*dy;xy+=w*dx*dy;
    }
    float gap=std::sqrt((xx-yy)*(xx-yy)+4*xy*xy);
    float mix=std::clamp(1.6f*(gap/(xx+yy+64.f)-.30f),0.f,1.f);
    if(mix==0)return;
    float total=0,sum[3]{};
    for(int j=0;j<4;j++)for(int i=0;i<4;i++){
        float x=i-1-u,y=j-1-v,r=x*x+y*y;
        float normal2=.5f*(r+((xx-yy)*(x*x-y*y)+4*xy*x*y)/gap);
        float w=std::exp(-.58f*r-2.95f*normal2);
        total+=w;
        auto p=at(i,j);
        for(int c=0;c<3;c++)sum[c]+=w*p[c];
    }
    for(int c=0;c<3;c++)rgb[c]+=mix*(sum[c]/total-rgb[c]);
}
inline std::vector<uint8_t> scaleRect(const uint8_t* src,int width,int height,int stride,int scale,bool sharp,bool edge,bool repeatX,bool repeatY){
    const int size=width*scale,rows=height*scale;
    std::vector<Axis> xs,ys;
    for(int i=0;i<size;i++)xs.emplace_back(i,scale,width,repeatX);
    for(int i=0;i<rows;i++)ys.emplace_back(i,scale,height,repeatY);
    std::vector<uint8_t> out(size_t(size)*rows*4);
    for(int y=0;y<rows;y++)for(int x=0;x<size;x++){
        const Axis &u=xs[x],&v=ys[y];
        const auto at=[&](int i,int j){return src+v.p[j]*stride+4*u.p[i];};
        auto dst=&out[(size_t(y)*size+x)*4];
        float cubic[3]{},linear[3]{},alpha=0;
        int lo[]={255,255,255},hi[]={0,0,0};
        bool opaque=true;
        for(int j=0;j<4;j++)for(int i=0;i<4;i++){
            const auto p=at(i,j);
            const float w=u.w[i]*v.w[j];
            opaque&=p[3]==255;
            for(int c=0;c<3;c++)cubic[c]+=w*p[c];
            if((i==1||i==2) && (j==1||j==2)){
                const float a=p[3]*(i==1?1-u.t:u.t)*(j==1?1-v.t:v.t);
                alpha+=a;
                for(int c=0;c<3;c++){
                    linear[c]+=a*p[c];
                    lo[c]=std::min(lo[c],int(p[c]));
                    hi[c]=std::max(hi[c],int(p[c]));
                }
            }
        }
        // Never apply negative filter lobes across alpha boundaries.
        dst[3]=uint8_t(alpha+.5f);
        for(int c=0;c<3;c++)linear[c]=alpha>0?linear[c]/alpha:at(1,1)[c];
        float detail=0;
        if(opaque && sharp){
            for(int c=0;c<3;c++)detail+=(cubic[c]-linear[c])*(c==1?.59f:c==0?.30f:.11f);
            detail=std::clamp(detail*1.6f,-10.f,10.f);
        }
        if(opaque && edge)directional(at,u.t,v.t,cubic);
        for(int c=0;c<3;c++){
            float s=opaque?std::clamp(cubic[c]+detail,float(lo[c]),float(hi[c])):linear[c];
            dst[c]=uint8_t(s+.5f);
        }
    }
    return out;
}
}
