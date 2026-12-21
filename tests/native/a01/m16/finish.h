#pragma once
// Desktop probe for a single fingerprinted draw. UVs and pixels live in private
// storage only. The other draws see the original GL attribute and texture.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace finish_study {
struct Island {
    float left,right,top,bottom;
    int px,py,scale;
};
constexpr int W=1024,H=1520;
constexpr Island islands[]={
    {243.7f,248.3f,661.9f,766.4f,32,32,8},     // protection hood, shared mirrored sides
    {242.7f,317.4f,112.1f,124.7f,160,32,10},   // rear plate
    {182.1f,245.3f,92.1f,109.5f,160,192,10},   // horizontal surface
    {303.4f,338.5f,62.3f,81.7f,160,416,11},    // ring
    {189.8f,213.8f,541.5f,559.5f,608,416,10},  // side fastener
    {1.f,57.f,640.f,723.f,32,960,6},            // original button artwork
};
inline int island(float u,float v){
    for(int n=0;n<6;n++){
        const auto& a=islands[n];
        if(u>=a.left && u<=a.right && v>=a.top && v<=a.bottom)return n;
    }
    return -1;
}
inline float clamp(float x){return std::clamp(x,0.f,1.f);}
inline float mix(float a,float b,float t){return a+(b-a)*t;}
inline float smooth(float a,float b,float x){
    float t=clamp((x-a)/(b-a));
    return t*t*(3.f-2.f*t);
}
inline float line(float x,float center,float radius){
    float q=std::abs(x-center)/radius;
    return 1.f-smooth(.15f,1.f,q);
}
inline float rnd(int x,int y){
    uint32_t h=uint32_t(x)*0x8da6b343u+uint32_t(y)*0xd8163841u;
    h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;
    return float(h&65535)/32768.f-1.f;
}
inline float grain(float x,float y){
    int a=int(std::floor(x)),b=int(std::floor(y));
    float s=smooth(0,1,x-a),t=smooth(0,1,y-b);
    return mix(mix(rnd(a,b),rnd(a+1,b),s),mix(rnd(a,b+1),rnd(a+1,b+1),s),t);
}
inline float box(float x,float y,float a,float b,float radius){
    const float u=std::abs(x)-a+radius,v=std::abs(y)-b+radius;
    return std::hypot(std::max(0.f,u),std::max(0.f,v))+std::min(0.f,std::max(u,v))-radius;
}
inline float shade(int n,float u,float v){
    const float micro=grain(u*8.4f,v*8.4f);
    const float satin=grain(.75f*u,8.f*v);
    const float cloud=grain(.31f*u,.31f*v);
    const float wear=smooth(.12f,.74f,grain(2.1f*u,2.1f*v)+.34f*micro);
    const float texture=2.4f*micro+1.3f*satin+2.2f*cloud;
    if(n==0){
        // The original strip has only 4.45 texels across the rolled edge.
        const float t=(u-243.77f)/4.45f;
        float l=44.f+12.f*line(v,667.f,31.f)-6.f*smooth(697,766,v)+3.8f*grain(2*u,.12f*v);
        l+=10.f*smooth(.34f,.93f,t);
        l-=18.f*(1.f-smooth(.00f,.12f,t))+23.f*smooth(.91f,1.02f,t);
        l+=(23.f+30.f*wear)*line(t,.86f,.087f)+(12.f+9.f*wear)*line(t,.105f,.061f);
        l+=line(v,681.f,2.6f)*8.f+line(v,690.9f,2.1f)*6.f;
        l+=line(v,765.7f,.4f)*14.f;
        return l+texture;
    }
    if(n==1){
        const float x=u-242.81f,y=v-112.22f;
        // Cool, brushed dark metal. The existing long inset turns around the corner.
        float l=46.f+7.f*line(y,2.8f,4.f)+7.f*line(x,62.f,15.f);
        l+=5.f*line(x,14.3f,1.6f)-7.f*smooth(67,74,x);
        l+=1.9f*satin+texture;
        l+=line(y,.37f,.42f)*(24.f+21.f*wear)-13.f*line(y,0.f,.24f);
        l-=14.f*smooth(11.25f,12.5f,y);
        l+=(11.f+13.f*wear)*line(y,11.62f,.32f);
        float d=box(x-13.9f,y-7.73f,20.2f,1.92f,.56f);
        float recess=11.f+3.f*cloud+3.f*smooth(6.8f,9.25f,y);
        recess+=18.f*smooth(6.7f,7.28f,y)*(1.f-smooth(8.43f,8.81f,y))*(1.f-smooth(30.7f,31.3f,x));
        recess+=line(y,7.14f,.19f)*(12.f+5.f*satin)*(1.f-smooth(30.7f,31.3f,x));
        l=mix(l,recess,1.f-smooth(-.18f,.06f,d));
        l+=line(d,.17f,.21f)*(y>7.73f?19.f+9.f*wear:-13.f);
        // A couple of tiny polished edge nicks, following the long axis.
        l+=line(y+.069f*(x-53.f),2.6f,.105f)*line(x,53.f,3.3f)*15.f;
        l+=line(y-.023f*(x-20.f),4.48f,.092f)*line(x,20.f,1.9f)*10.f;
        return l;
    }
    if(n==2){
        float x=std::abs(u-213.69f),y=std::abs(v-100.83f);
        float d=std::min({31.45f-x,8.54f-y,(35.18f-x-y)*.7071f});
        float l=31.f+4.f*line(v,106.f,5.2f)+texture*.77f;
        l-=10.f*(1.f-smooth(6.f,17.f,x))*(1.f-smooth(3.f,7.f,y));
        l+=line(d,.39f,.34f)*(16.f+15.f*wear);
        return l-8.f*(1.f-smooth(-.03f,.25f,d));
    }
    if(n==3){
        float x=u-322.21f,y=v-62.4f,r=std::hypot(x,y);
        float a=std::atan2(y,x);
        float l=38.f+7.f*std::cos(a-1.1f)+texture;
        l+=5.f*line(r,13.32f,.83f);
        float gap=smooth(13.88f,14.5f,r)*(1.f-smooth(16.32f,16.97f,r));
        l=mix(l,9.f+1.2f*cloud+1.7f*micro+5.f*line(r,15.99f,.6f),gap);
        l+=line(r,13.86f,.31f)*(25.f+14.f*wear);
        l+=line(r,16.99f,.32f)*(34.f+13.f*wear);
        l+=8.f*smooth(16.9f,17.58f,r);
        l-=12.f*smooth(18.05f,18.95f,r);
        return l;
    }
    float x=u-201.78f,y=v-552.05f,r=std::hypot(x,y);
    float l=34.f-.68f*y+texture;
    float d=std::max(std::abs(y),.8660254f*std::abs(x)+.5f*std::abs(y));
    l+=line(d,6.89f,.56f)*(22.f+16.f*wear)-10.f*smooth(7.f,8.5f,d);
    l+=line(r,4.6f,.43f)*(14.f+6.f*wear);
    l=mix(l,11.f+.38f*texture,1.f-smooth(3.8f,4.27f,r));
    return l;
}

}
#include "body.h"
namespace finish_study {
inline void upload(){
    std::vector<uint8_t> art(336*498*3);
    const char* path=std::getenv("RD_FINISH_PANEL");
    std::ifstream input(path?path:"",std::ios::binary);
    if(!input.read(reinterpret_cast<char*>(art.data()),art.size())||input.peek()!=EOF)
        throw std::runtime_error("missing 553 button artwork");
    // Each tile gets its own apron and mip chain. Do not touch unrelated atlas cells.
    for(int n=0;n<6;n++){
        const auto& a=islands[n];
        int w=(int(std::ceil((a.right-a.left)*a.scale))+47)&~15;
        int h=(int(std::ceil((a.bottom-a.top)*a.scale))+47)&~15;
        if(a.px+w-16>W || a.py+h-16>H)throw std::runtime_error("detail sheet overflow");
        std::vector<uint8_t> pixels(w*h*4);
        for(int j=0;j<h;j++)for(int i=0;i<w;i++){
            float u=std::clamp(a.left+(i-15.5f)/a.scale,a.left,a.right);
            float v=std::clamp(a.top+(j-15.5f)/a.scale,a.top,a.bottom);
            auto p=pixels.data()+4*(j*w+i);
            if(n==5){
                int x=std::clamp(i-16,0,335),y=std::clamp(j-16,0,497);
                std::memcpy(p,art.data()+3*(y*336+x),3);
                p[3]=255;
                continue;
            }
            float l=shade(n,u,v);
            p[0]=uint8_t(std::clamp(std::lround(l*.99f),0l,255l));
            p[1]=uint8_t(std::clamp(std::lround(l),0l,255l));
            p[2]=uint8_t(std::clamp(std::lround(l*1.01f),0l,255l));
            p[3]=255;
        }
        for(int level=0;level<=4;level++){
            glTexSubImage2D(GL_TEXTURE_2D,level,(1024+a.px-16)>>level,(a.py-16)>>level,
                            w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            if(level==4)break;
            for(int y=0;y<h/2;y++)for(int x=0;x<w/2;x++)for(int c=0;c<4;c++){
                auto p=pixels.data()+(y*2*w+x*2)*4+c;
                pixels[(y*w/2+x)*4+c]=uint8_t((p[0]+p[4]+p[4*w]+p[4*w+4]+2)/4);
            }
            w/=2;h/=2;
        }
    }
    std::fprintf(stderr,"study finish=6 levels=5\n");
}

template<class GLState>
inline void draw(GLState& gl,const uint32_t* args,const void* indices){
    GLint program=0;
    glGetIntegerv(GL_CURRENT_PROGRAM,&program);
    GLint k=glGetAttribLocation(program,"TexCoord0");
    if(k<0||gl.array||gl.element||args[1]!=1155||args[2]!=GL_UNSIGNED_SHORT)
        throw std::runtime_error("unexpected M16 index source");
    const auto& attr=gl.attribs.at(k);
    if(!attr.enabled||!attr.client||attr.width!=8||attr.step!=32)
        throw std::runtime_error("unexpected M16 UV layout");
    const uint8_t* src=gl.ptr(attr.offset,491*attr.step+8);
    std::array<std::array<float,2>,492> coords{};
    std::array<int,492> group{};
    for(unsigned j=0;j<coords.size();j++){
        auto& pt=coords[j];
        std::memcpy(pt.data(),src+j*attr.step,8);
        float u=pt[0]*1024,v=pt[1]*1024;
        if(!std::isfinite(u)||!std::isfinite(v)||u>=512)
            throw std::runtime_error("reserved region not empty");
        group[j]=island(u,v);
    }
    // Two other faces have endpoints inside the button rectangle. Exclude
    // incomplete triangles before assigning coordinates to the control panel.
    for(unsigned i=0;i<1155;i+=3){
        uint16_t tri[3];
        std::memcpy(tri,static_cast<const uint8_t*>(indices)+2*i,6);
        if(group.at(tri[0])!=5 || group.at(tri[1])!=5 || group.at(tri[2])!=5)
            for(auto j:tri)if(group.at(j)==5)group[j]=-1;
    }
    for(unsigned j=0;j<coords.size();j++){
        int key=group[j];
        auto& pt=coords[j];
        float u=pt[0]*1024,v=pt[1]*1024;
        if(key<0){
            if(gl.textures.body){
                int part=body_study::piece(u,v,gl.textures.wear);
                if(part>=0){
                    pt=body_study::toAtlas(part,u,v);
                    group[j]=6+part;
                }
            }
            continue;
        }
        const auto& a=islands[key];
        pt={(1024+a.px+(u-a.left)*a.scale)/2048,(a.py+(v-a.top)*a.scale)/2048};
    }
    std::array<unsigned,11> counts{};
    for(unsigned i=0;i<1155;i+=3){
        uint16_t tri[3];
        std::memcpy(tri,static_cast<const uint8_t*>(indices)+2*i,6);
        int g=group.at(tri[0]);
        if(g!=group.at(tri[1]) || g!=group.at(tri[2]))throw std::runtime_error("partial UV remap");
        if(g>=0)counts[g]++;
    }
    std::array<unsigned,11> expected{30,8,6,4,12,28};
    if(gl.textures.body)expected={30,8,6,4,12,28,37,16,10,12};
    if(gl.textures.wear)expected[10]=26;
    if(counts!=expected)throw std::runtime_error("unexpected M16 islands");
    glVertexAttribPointer(k,2,GL_FLOAT,GL_FALSE,8,coords.data());
    glDrawElements(args[0],args[1],args[2],indices);
    glVertexAttribPointer(k,2,GL_FLOAT,GL_FALSE,attr.step,src);
    static bool reported=false;
    if(!reported){
        int changed=gl.textures.wear?189:gl.textures.body?163:88;
        std::fprintf(stderr,"study remap=%d unchanged=%d\n",changed,385-changed);
        reported=true;
    }
}
}
