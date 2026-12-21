#pragma once
// This layer belongs exclusively to the fingerprinted first-person proxy.
// Use original texture coordinates so the wear stays on the surface during recoil.
namespace wear_study {
using namespace finish_study;
inline float wornRail(float u,float v){
    const float speck=grain(4.8f*u,9.f*v),brushed=grain(.62f*u,10.1f*v);
    const float mottling=grain(.27f*u,.62f*v);
    const float polish=smooth(.14f,.68f,grain(1.34f*u,2.68f*v)+.26f*speck);
    const float texture=3.f*speck+2.7f*brushed+2.1f*mottling;
    const float edge=std::min(v-126.27f,141.87f-v);
    const float axis=std::abs(v-134.07f);
    // The shallow rear pad is continuous. Only the forward part is slotted.
    float l=35.f+6.f*line(axis,3.6f,6.2f)+texture+5.f*line(u,335.f,6.f);
    if(u<309.f){
        float phase=std::remainder(u-307.5f,7.f);
        float d=std::abs(phase)-1.48f;
        l+=22.f*smooth(0.f,104.f,305.f-u);
        l=mix(8.f+2.f*speck,l,smooth(-.18f,.28f,d));
        l+=line(d,.28f,.48f)*(phase>0?35.f+19.f*polish:-9.f);
        l+=line(phase,2.53f,1.23f)*6.f;
        l+=line(phase,1.03f,.34f)*(5.f+3.f*speck);
    }else{
        l+=line(v+.076f*(u-325.f),130.f,.12f)*line(u,325.f,5.3f)*(17.f+12.f*polish);
        l+=line(v-.052f*(u-331.f),138.f,.13f)*line(u,331.f,2.9f)*16.f;
        l-=line(v-.052f*(u-331.f),138.19f,.12f)*line(u,331.f,2.9f)*6.f;
        l+=line(v+.23f*(u-316.f),137.f,.11f)*line(u,316.f,1.75f)*17.f;
    }
    float rim=std::min(edge,(342.45f-u)-.53f*axis);
    l+=line(rim,.23f,.26f)*(20.f+39.f*polish)+line(rim,.7f,.9f)*6.f;
    l-=line(rim,.02f,.13f)*13.f;
    if(u<309.f && edge<1.6f){
        const float d=std::abs(std::remainder(u-307.5f,7.f))-1.48f;
        l=mix(l,9.f+speck,(1.f-smooth(-.17f,.21f,d))*(1.f-smooth(.56f,1.5f,edge)));
    }
    if(v>141.87f){
        const float y=v-141.87f;
        l=27.f+texture+10.f*line(y,.78f,1.36f)-9.f*line(y,4.09f,1.8f);
        l+=line(y,.19f,.23f)*(31.f+27.f*polish);
        l+=line(y,5.71f,.34f)*(11.f+12.f*polish);
        l+=line(y,15.12f,.48f)*(12.f+16.f*polish);
        if(y<2.68f && u<309.f){
            // This bevel narrows from U=315.95 to 314.0. Follow the sloping
            // edge so every groove continues around the corner without a jump.
            float q=clamp(y/2.65f);
            float at=182.48f+(u-182.48f)*133.47f/(133.47f-1.95f*q);
            float phase=std::remainder(at-307.5f,7.f);
            float d=std::abs(phase)-1.48f+.48f*q;
            float shoulder=38.f+texture+9.f*line(y,1.64f,1.3f);
            shoulder+=line(y,.22f,.33f)*(20.f+24.f*polish);
            shoulder+=line(d,.29f,.52f)*(phase>0?23.f+18.f*polish:-8.f);
            float bevel=mix(9.f+speck,shoulder,smooth(-.21f,.22f,d));
            l=mix(bevel,l,smooth(1.63f,2.64f,y));
        }
        if(u>338.45f){
            // The three small UV rectangles wrap around the end face.
            l=35.f+texture+10.f*line(y,.88f,1.76f)+5.f*line(u,346.9f,6.1f);
            l+=line(y,.22f,.31f)*(32.f+34.f*polish);
            l-=12.f*line(y,14.99f,1.1f);
            l+=line(y,14.32f,.23f)*(14.f+14.f*polish);
        }
    }
    return l;
}

inline void sleeve(std::vector<uint8_t>& pixels){
    const char* path=std::getenv("RD_CUFF_MASK");
    std::ifstream f(path?path:"",std::ios::binary);
    std::vector<uint8_t> mask(1024*1024);
    if(!f.read(reinterpret_cast<char*>(mask.data()),mask.size())||f.peek()!=EOF||
        pixels.size()!=4*mask.size()||std::count(mask.begin(),mask.end(),1)!=382955)
        throw std::runtime_error("incorrect cuff mask");
    const auto original=pixels;
    int changed=0;
    for(int j=0;j<1024;j++)for(int i=0;i<1024;i++){
        int k=j*1024+i;
        if(!mask[k])continue;
        float u=(i+.5f)*.5f,v=(j+.5f)*.5f;
        // Curve through the existing cuff fold in the model's UV shell.
        float y=v-(238.f+std::abs(u-128.f)*.038f+std::max(0.f,u-170.f)*.088f);
        float blend=smooth(-104.f,-65.f,y)*(1.f-smooth(191.f,233.f,u));
        if(blend==0)continue;
        float avg=0.f,count=0.f;
        for(int dy=-12;dy<=12;dy+=3)for(int dx=-12;dx<=12;dx+=3){
            int p=k+dy*1024+dx;
            if(p>=0 && p<1024*1024 && mask[p]){
                avg+=original[4*p+1];count++;
            }
        }
        avg/=count;
        // Follow the underlying patches and folds, replacing the large printed
        // dots with small ripstop squares, twill threads and a bound double hem.
        float fine=grain(u*1.68f,v*1.91f),soft=grain(.43f*u,.58f*v);
        float patch=grain(.061f*u,.089f*v)+.45f*grain(.17f*u,.2f*v)+.19f*soft;
        float tan=smooth(.19f,.37f,patch),dark=1.f-smooth(-.45f,-.22f,patch);
        float x=u+.09f*y+.32f*soft;
        float q=y+.16f*grain(.22f*u,.1f*v);
        auto repeat=[](float a,float step){return std::remainder(a,step);};
        float weave=3.f*line(repeat(x+.72f*q,2.27f),0,.74f)+2.4f*line(repeat(q-.8f*x,2.15f),0,.68f);
        float grid=line(repeat(x,8.6f),0,.64f)+line(repeat(q,8.6f),0,.66f);
        float l=13.f+.69f*avg+14.f*tan-11.5f*dark+4.6f*fine+3.1f*soft+weave+2.6f*grid;
        float hem=smooth(-.5f,.35f,q);
        l*=1.f-.14f*hem;
        l-=18.f*line(q,-.62f,1.42f);
        l+=10.f*line(q,.64f,.94f);
        for(float seam:{2.9f,17.2f}){
            l-=9.f*line(q,seam,1.19f);
            l+=line(q,seam+.22f,.71f)*line(repeat(x,3.87f),0,1.62f)*(23.f+4.f*soft);
        }
        l-=10.f*line(q,19.8f,1.2f);
        const float tint[]={.94f+.083f*tan,1.f,.80f-.083f*tan+.064f*dark};
        for(int c=0;c<3;c++)pixels[4*k+c]=body_study::byte(mix(original[4*k+c],l*tint[c],blend));
        changed++;
    }
    for(size_t k=0;k<mask.size();k++)
        if(mask[k]>1||original[4*k+3]!=pixels[4*k+3]||
           (!mask[k]&&std::memcmp(&original[4*k],&pixels[4*k],4)))
            throw std::runtime_error("cuff escaped mask");
    if(!changed)throw std::runtime_error("empty sleeve");
    std::fprintf(stderr,"study cuff=%d protected=197\n",changed);
}
}
