#pragma once
// Extra desktop-only surfaces. Coordinates are in the original atlas, not screen pixels.
namespace body_study {
using finish_study::clamp;
using finish_study::mix;
using finish_study::smooth;
using finish_study::grain;
using finish_study::line;
using finish_study::box;
using Bytes=std::vector<uint8_t>;
inline uint8_t byte(float f){return static_cast<uint8_t>(std::clamp(std::lround(f),0l,255l));}
}
#include "wear.h"
namespace body_study {
struct Tile{
    float x,y,right,bottom,scale;
    int px,py,w,h;
    bool rotate;
    float scaleV=0;
    float vertical()const{return scaleV?scaleV:scale;}
};
constexpr Tile tiles[]={
    {1,1.7f,181.6f,110.8f,4, 32,1568,768,480,false},
    {1.9f,154.6f,169.1f,221.1f,2.5f, 800,1568,208,464,true},
    {176,184.7f,354.6f,205,4, 1184,688,752,128,false},
    {173.5f,206.4f,352.2f,232.4f,4, 1184,816,752,144,false},
    // The lower right corner is free only on the private M16 proxy.
    {182.4f,126.2f,356.4f,157.6f,5.5f,1040,1552,992,416,false,12.f}
};
inline int piece(float u,float v,bool wear){
    for(int j=0;j<(wear?5:4);j++){
        const auto& t=tiles[j];
        if(u>=t.x&&v>=t.y&&u<=t.right&&v<=t.bottom &&
           (j!=0||v<82.f||u<76.f))return j;
    }
    return -1;
}
inline std::array<float,2> toAtlas(int j,float u,float v){
    const auto& t=tiles[j];
    float a=(u-t.x)*t.scale,b=(v-t.y)*t.vertical();
    return {(t.px+(t.rotate?b:a))/2048.f,(t.py+(t.rotate?a:b))/2048.f};
}
inline float cycle(float x,float spacing){return std::remainder(x,spacing);}
inline float surface(int j,float u,float v){
    float pin=grain(3.9f*u,3.9f*v),rough=grain(.52f*u,.68f*v);
    float patina=grain(.12f*u,.17f*v),brush=grain(.27f*u,3.6f*v);
    float wear=smooth(.05f,.72f,rough+.36f*pin+.13f*patina);
    float fleck=pin*3.f+rough*1.8f+patina*2.5f;
    if(j==0){
        // Curved receiver and its long break in finish. Keep the old markings below it.
        float z=v-.007f*u;
        float barrel=smooth(18.1f,20.3f,z)*(1-smooth(34.f,43.f,z));
        float c=24.f+barrel*(22.f+23.f*line(z,27.5f,10.2f));
        c+=10.f*line(z,26.9f,3.2f)+2.f*brush+fleck;
        c-=14.f*line(z,18.1f,1.4f)+11.f*line(z,43.7f,1.05f);
        c+=(17.f+16.f*wear)*line(z,19.58f,.42f);
        c+=(9.f+10.f*wear)*line(z,36.45f,.5f);
        c+=(19.f+21.f*wear)*line(z,45.54f,.59f);
        c+=7.f*line(z,46.2f,1.4f);
        c-=9.f*line(u,4.f,1.4f);
        c+=line(u,5.02f,.57f)*(11.f+11.f*wear);
        // Low-contrast handling marks following the barrel, no new controls or lettering.
        c+=line(z+.089f*(u-90),30.65f,.23f)*line(u,90,8.2f)*(15+wear*13);
        c+=line(z-.045f*(u-59),33.1f,.24f)*line(u,59,4.7f)*(11+wear*10);
        c+=line(z+.14f*(u-99),40.2f,.22f)*line(u,99,4.f)*12;
        return c;
    }
    if(j==1){
        // Twelve openings in a recessed band. A dark lip on one side and
        // narrow polished shoulder on the other make the existing grooves legible.
        float a=cycle(u-7.7f,13.73f);
        float l=33.f+7.f*line(v,186.5f,2.7f)+10.f*line(v,197.f,2.25f);
        l+=fleck*.78f+brush;
        float d=box(a,v-191.9f,2.64f,3.26f,.94f);
        float opening=5.f+1.6f*rough+5.f*line(a,1.96f,.6f);
        l=mix(opening,l,smooth(-.35f,.24f,d));
        l+=line(d,.32f,.53f)*(a<0?16.f+14.f*wear:-8.f);
        l+=line(v,187.16f,.49f)*(17.f+15.f*wear);
        l+=line(v,196.35f,.47f)*(21.f+12.f*wear);
        l-=line(v,185.44f,.47f)*14.f;
        l+=13.f*line(v,201.f,4.1f);
        return l;
    }
    // Molded handguard. Register each flute to the original UV strip.
    const bool top=j==2;
    float mid=top?194.2f:218.65f;
    float phase=cycle(u-(top?192.35f:189.3f),8.55f);
    float z=std::abs(v-mid);
    float l=(top?57.f:37.f)+fleck+7.f*line(z,4,5.2f);
    l+=7.f*line(phase,1.6f,3.6f)-19.f*line(phase,-.56f,1.37f);
    l+=line(phase,.45f,.57f)*(28.f+16.f*wear);
    l-=12.f*line(phase,-1.35f,.4f);
    l+=line(z,8.83f,.5f)*(13.f+10.f*wear);
    l-=line(z,9.47f,.52f)*14.f;
    l-=line(u,top?245.6f:262.3f,1.14f)*19.f;
    return l;
}

inline float sample(const Bytes& pixels,float u,float v,int channel){
    float x=2*u-.5f,y=2*v-.5f;
    int i=int(x),j=int(y);
    auto p=pixels.data()+4*(j*2048+i)+channel;
    return mix(mix(p[0],p[4],x-i),mix(p[8192],p[8196],x-i),y-j);
}
struct Sheet{
    std::array<Bytes,5> data;
    int count=4;
    void prepare(const Bytes& original,bool wear){
        count=wear?5:4;
        if(original.size()!=2048*2048*4)throw std::runtime_error("unexpected atlas size");
        for(int n=0;n<count;n++){
            const auto& t=tiles[n];auto& out=data[n];
            out.resize(t.w*t.h*4);
            for(int y=0;y<t.h;y++)for(int x=0;x<t.w;x++){
                float u=std::clamp(t.x+((t.rotate?y:x)-15.5f)/t.scale,t.x,t.right);
                float v=std::clamp(t.y+((t.rotate?x:y)-15.5f)/t.vertical(),t.y,t.bottom);
                float l=n==4?wear_study::wornRail(u,v):surface(n,u,v);
                float blend=1;
                if(n==0)blend=smooth(14.f,19.f,v)*(1-smooth(46.3f,50.f,v))*(1-smooth(148.f,161.f,u));
                if(n==1)blend=smooth(180.f,186.f,v)*(1-smooth(199.f,205.f,v));
                auto p=out.data()+4*(y*t.w+x);
                for(int c=0;c<3;c++)p[c]=byte(mix(sample(original,u,v,c),l*(c==0?1.05f:c==1?1.f:.938f),blend));
                p[3]=255;
            }
        }
    }
    void upload(){
        for(int n=0;n<count;n++){
            const auto& t=tiles[n];int w=t.w,h=t.h;
            auto pixels=data[n];
            if(pixels.size()!=size_t(w*h*4))throw std::runtime_error("missing detail tile");
            for(int mip=0;mip<=4;mip++){
                glTexSubImage2D(GL_TEXTURE_2D,mip,(t.px-16)>>mip,(t.py-16)>>mip,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                if(mip==4)break;
                for(int y=0;y<h/2;y++)for(int x=0;x<w/2;x++)for(int c=0;c<4;c++){
                    auto p=pixels.data()+4*(y*2*w+x*2)+c;
                    pixels[4*(y*w/2+x)+c]=uint8_t((p[0]+p[4]+p[w*4]+p[w*4+4]+2)/4);
                }
                w/=2;h/=2;
            }
        }
        std::fprintf(stderr,"study body=%d levels=5\n",count);
    }
};

inline void glove(Bytes& pixels){
    const char* path=std::getenv("RD_PALM_MASK");
    std::ifstream f(path?path:"",std::ios::binary);
    Bytes mask(1024*1024);
    if(!f.read(reinterpret_cast<char*>(mask.data()),mask.size())||f.peek()!=EOF||
        pixels.size()!=4*mask.size()||std::count(mask.begin(),mask.end(),1)!=186704)
        throw std::runtime_error("incorrect palm mask");
    const auto source=pixels;
    unsigned applied=0;
    for(int j=0;j<1024;j++)for(int i=0;i<1024;i++){
        int k=j*1024+i;
        if(!mask[k])continue;
        float u=(i+.5f)*.5f,v=(j+.5f)*.5f;
        // Local grain follows the visible thumb and curls across the heel of the palm.
        float x=u-341.f,y=v-412.f;
        float t=.73f*x+.684f*y,p=.73f*y-.684f*x;
        float blend=smooth(334.f,354.f,v)*(1-smooth(410.f,443.f,u));
        if(blend==0)continue;
        float shade=0;
        for(int dy=-8;dy<=8;dy+=2)for(int dx=-8;dx<=8;dx+=2){
            int probe=k+dy*1024+dx;
            if(probe<0||probe>=1024*1024||!mask[probe])probe=k;
            shade+=source[probe*4+1];
        }
        shade/=81.f;
        float micro=grain(2.06f*t,2.1f*p);
        float soft=grain(.24f*t,.29f*p);
        float dust=grain(.072f*t,.064f*p);
        float stitch=cycle(t+.12f*p,3.6f);
        float grainU=cycle(t+.95f*p,2.65f),grainV=cycle(p-.95f*t,2.65f);
        float weave=3.7f*line(grainU,0,.85f)+3.1f*line(grainV,0,.81f)-2.1f;
        float cloth=22.f+.42f*std::clamp(shade,6.f,51.f)+weave+3.7f*micro+3.f*soft+2.1f*dust;
        float curve=1.4f+.17f*t+3.1f*std::sin(t*.048f);
        float edge=p-curve;
        float pad=smooth(-.52f,.52f,edge);
        float leather=17.f+.33f*shade+4.2f*micro+3.f*soft+2.7f*dust;
        // Raised binding and a restrained, broken thread highlight.
        float l=mix(cloth,leather,pad);
        l-=13.f*line(edge,-.36f,1.13f);
        l+=6.7f*line(edge,.96f,1.1f);
        l-=7.f*line(edge,2.36f,.72f);
        l+=line(edge,2.4f,.67f)*line(stitch,0,1.54f)*(16.f+3.f*soft);
        float joint=t-26.f+.25f*p+.011f*p*p;
        float tip=smooth(-.7f,.7f,joint);
        float cap=21.f+.36f*shade+5.3f*micro+2.4f*dust+1.9f*soft;
        cap+=3.3f*line(cycle(t-.26f*p,3.6f),0,.91f);
        l=mix(l,cap,tip);
        l-=13.f*line(joint,-.66f,1.45f);
        l+=6.f*line(joint,.67f,.91f);
        l+=line(joint,2.08f,.76f)*line(cycle(p,3.4f),0,1.29f)*14.f;
        float cuff=t+66.f-.21f*p;
        l-=9.f*line(cuff,0,1.1f)+5.f*line(cuff,-4.4f,.82f);
        l+=line(cuff,-1.82f,.77f)*line(cycle(p,3.3f),0,1.52f)*16.f;
        float olive=(1-pad)*(1-tip);
        float tint[3]={.965f+.052f*olive,1.f+.05f*olive,.89f-.19f*olive};
        for(int c=0;c<3;c++)pixels[k*4+c]=byte(mix(source[k*4+c],l*tint[c],blend));
        applied++;
    }
    for(size_t k=0;k<mask.size();k++){
        if(mask[k]>1 || pixels[4*k+3]!=source[4*k+3] ||
           (!mask[k] && std::memcmp(pixels.data()+4*k,source.data()+4*k,4)))
            throw std::runtime_error("glove mask or alpha mismatch");
    }
    std::fprintf(stderr,"study palm=%u protected=184\n",applied);
}
}
