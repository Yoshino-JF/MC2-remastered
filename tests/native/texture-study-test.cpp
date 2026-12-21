#include "texture-study.h"
#include <cassert>

int main(int argc,char** argv){
#ifdef RD_M16_STUDY
    if(argc==2){
        constexpr int side=1024,area=side*side;
        std::vector<uint8_t> masks(3*area),used(area);
        std::ifstream input(argv[1],std::ios::binary);
        assert(input.read(reinterpret_cast<char*>(masks.data()),masks.size())&&input.peek()==EOF);
        // Include each tile's gutter. Alignment preserves separation through mip 4.
        auto occupy=[&](int x,int y,int w,int h,bool checkOriginal,bool privateOnly=false){
            assert(((x|y|w|h)&15)==0 && x>=0 && y>=0 && x+w<=2048 && y+h<=2048);
            for(int j=y/2;j<(y+h)/2;j++)for(int i=x/2;i<(x+w)/2;i++){
                int k=j*side+i;
                assert(!used[k]);
                if(checkOriginal)assert(!masks[k]&&(privateOnly||!masks[k+area])&&!masks[k+2*area]);
                used[k]=1;
            }
        };
        for(const auto& a:finish_study::islands)
            occupy(1024+a.px-16,a.py-16,(int(std::ceil((a.right-a.left)*a.scale))+47)&~15,
                   (int(std::ceil((a.bottom-a.top)*a.scale))+47)&~15,false);
        for(const auto& t:body_study::tiles){
            assert((t.right-t.x)*t.scale+32 <= (t.rotate?t.h:t.w));
            assert((t.bottom-t.y)*t.vertical()+32 <= (t.rotate?t.w:t.h));
            occupy(t.px-16,t.py-16,t.w,t.h,true,&t==&body_study::tiles[4]);
        }
        std::puts("PASS four body tiles and one M16-only rail tile clear of active UVs and finish tiles through mip 4");
        // Check the center of each recess on the top and the tapering side.
        for(int n=0;n<18;n++){
            float center=307.5f-7.f*n;
            for(float v:{134.f,142.8f,143.35f}){
                float scale=1.f-1.95f*std::max(0.f,v-141.87f)/(2.65f*133.47f);
                auto at=[&](float u){return wear_study::wornRail(182.48f+(u-182.48f)*scale,v);};
                assert(at(center)+10.f<at(center-3.f)&&at(center)+10.f<at(center+3.f));
            }
        }
        for(float u=310.f;u<338.f;u+=.25f)assert(wear_study::wornRail(u,134.f)>20.f);
        std::puts("PASS rail recesses continue down the bevel, rear pad remains solid");
    }
#endif
    using texture_study::scaleImage;
    for(int scale:{2,4})for(int mode:{0,1,2}){
        // Two pixels plus one padding pixel per row. Padding must never be sampled.
        const uint8_t solid[]={27,64,189,255, 27,64,189,255, 255,255,0,1,
                               27,64,189,255, 27,64,189,255, 0,0,255,255};
        auto render=[&](const uint8_t* p){return scaleImage(p,2,12,scale,mode==1,mode==2);};
        auto flat=render(solid);
        assert(flat.size()==size_t(16*scale*scale));
        for(size_t i=0;i<flat.size();i+=4)assert(std::memcmp(flat.data()+i,solid,4)==0);

        const uint8_t alpha[]={255,0,0,255, 0,255,0,0, 0,0,0,0,
                               255,0,0,255, 0,255,0,0, 0,0,0,0};
        auto fade=render(alpha);
        for(int y=0;y<2*scale;y++)for(int x=0;x<2*scale;x++){
            auto p=fade.data()+4*(y*2*scale+x);
            float coverage=std::clamp(1.5f-(x+.5f)/scale,0.f,1.f);
            assert(p[3]==uint8_t(255*coverage+.5f));
            if(p[3])assert(p[0]==255 && !p[1] && !p[2]);
        }

        const uint8_t step[]={40,40,40,255, 190,190,190,255, 0,0,0,0,
                              40,40,40,255, 190,190,190,255, 0,0,0,0};
        auto edge=render(step);
        for(int y=0;y<2*scale;y++)for(int x=0;x<2*scale;x++){
            auto p=edge.data()+4*(y*2*scale+x);
            assert(p[0]>=40 && p[0]<=190 && p[0]==p[1] && p[1]==p[2] && p[3]==255);
            if(x)assert(p[0]>=p[-4]);
            assert(p[0]+edge[4*(2*scale-1-x)]==230);
        }
    }
    std::puts("PASS 2x/4x flat, row padding, straight alpha, monotone step and texel centers");
    {
        using namespace rail_study;
        std::vector<uint8_t> rgba(side*side*4,32),patch;
        std::vector<int8_t> detail(side*side);
        for(size_t i=3;i<rgba.size();i+=4)rgba[i]=uint8_t(i/4);
        auto changed=bake(rgba,detail,patch);
        assert(changed>0 && patch.size()==width*height*4);
        for(int y=0;y<height;y++)for(int x=0;x<width;x++){
            assert(patch[(y*width+x)*4+3]==rgba[((y+y0*2)*side+x+x0*2)*4+3]);
        }
        auto green=[&](int x){return patch[(16*width+2*(x-x0))*4+1];};
        for(int x=187;x<=306;x+=7){
            assert(green(x+1)<green(x+3) && green(x+3)>green(x+5));
        }
        assert(green(322)==green(325));
        detail.pop_back();
        try{bake(rgba,detail,patch);assert(false);}catch(const std::runtime_error&){}
        std::puts("PASS rail pitch, rear pad, alpha and short input rejection");
    }
}
