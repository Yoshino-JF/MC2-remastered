#pragma once
// Desktop-only probe. Use the production atlas fingerprint, mesh filter and mip path.
#include "a01/m16/rail.h"
#ifdef RD_M16_STUDY
#include <GLES2/gl2.h>
#include "a01/m16/finish.h"
#include "m16-pack.h"
#else
#include "../../native/preview/texture_pack.h"
#endif
#include <cmath>
#include <cstdlib>
#include <stdexcept>

#include "../../native/preview/texture_scale.h"
namespace texture_study {
inline std::vector<uint8_t> scaleImage(const uint8_t* src,int side,int stride,int scale,bool sharp,bool edge){
    return texture_scale::scaleRect(src,side,side,stride,scale,sharp,edge,false,false);
}
}
struct TexturePackProbe : TexturePack {
    bool ready[2]{};
    bool sharp=false,edge=false,sight=false,panel=false,material=false,rail=false;
    void open(const char* path){
        if(!path || !*path)return;
        const char *mode=std::getenv("RD_STUDY_MODE");
        sight=mode && std::strcmp(mode,"sight4")==0;
        rail=mode && std::strcmp(mode,"rail2")==0;
#ifdef RD_M16_STUDY
        cuff=mode && std::strcmp(mode,"cuff2")==0;
        wear=cuff || (mode && std::strcmp(mode,"wear2")==0);
        palm=wear || (mode && std::strcmp(mode,"palm2")==0);
        body=palm || (mode && std::strcmp(mode,"body2")==0);
        finish=body || (mode && std::strcmp(mode,"finish2")==0);
        rail|=finish;
#endif
        material=rail || (mode && std::strcmp(mode,"material2")==0);
        panel=material || (mode && std::strcmp(mode,"panel2")==0);
        if(panel)mode="sharp2";
        if(sight)mode="sharp4";
        edge=mode && std::strcmp(mode,"edge2")==0;
        if(!mode || (!edge && std::strcmp(mode,"cubic") && std::strcmp(mode,"sharp2") && std::strcmp(mode,"sharp4")))
            throw std::runtime_error("invalid study mode");
        sharp=!edge && std::strcmp(mode,"cubic")!=0;
        selected=true;
        // A private scratch stream, automatically deleted on close. Never open a user pack.
        file.reset(std::fopen(path,"w+bxD"));
        if(!file)throw std::runtime_error("cannot create exclusive scratch stream");
        slots[0].side=std::strcmp(mode,"sharp4")==0?4096:2048;
        slots[1].side=1024;
    }
    void observe(const uint32_t* a,const uint8_t* data,unsigned row,bool sub){
        TexturePack::observe(a,data,row,sub);
        if(!file || sub || !data || a[0]!=GL_TEXTURE_2D || a[1] || sources.empty())return;
        GLint id=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);
        auto it=sources.find(id);
        if(it==sources.end() || ready[it->second])return;
        unsigned i=it->second;
        auto &s=slots[i];
        auto start=std::chrono::steady_clock::now();
        auto pixels=texture_study::scaleImage(data,a[3],row,s.side/a[3],sharp,edge);
#ifdef RD_M16_STUDY
        // Keep a common far-field color independent of the local detail and sight layers.
        if(i==0 && s.side==2048){
            uint64_t sum[4]{};
            const size_t count=pixels.size()/4;
            for(size_t j=0;j<count;j++)for(int c=0;c<4;c++)sum[c]+=pixels[j*4+c];
            for(int c=0;c<4;c++)m16Mean[c]=uint8_t((sum[c]+count/2)/count);
            std::fprintf(stderr,"study mip11=%u,%u,%u,%u\n",m16Mean[0],m16Mean[1],m16Mean[2],m16Mean[3]);
        }
#endif
        if(material && i==0){
            const char* path=std::getenv("RD_M16_DETAIL");
            std::unique_ptr<FILE,decltype(&std::fclose)> input(path?std::fopen(path,"rb"):nullptr,std::fclose);
            std::vector<int8_t> detail(2048*2048);
            if(s.side!=2048 || !input || std::fread(detail.data(),1,detail.size(),input.get())!=detail.size() || std::fgetc(input.get())!=EOF)
                throw std::runtime_error("invalid M16 detail");
            unsigned changed=0;
            for(size_t j=0;j<detail.size();j++)if(detail[j]){
                auto p=&pixels[4*j];
                float light=std::clamp((p[0]+p[1]+p[2])/135.f,.2f,1.4f);
                int delta=int(std::round(light*detail[j]));
                changed+=delta!=0;
                for(int c=0;c<3;c++)p[c]=uint8_t(std::clamp(int(p[c])+delta,0,255));
            }
            std::fprintf(stderr,"study detail=%u alpha=preserved\n",changed);
#ifdef RD_M16_STUDY
            if(rail)std::fprintf(stderr,"study rail=%u\n",rail_study::bake(pixels,detail,railPatch));
#endif
        }
        if((sight || panel) && i==0){
            const char* path=std::getenv("RD_SIGHT_RGB");
            std::unique_ptr<FILE,decltype(&std::fclose)> art(path?std::fopen(path,"rb"):nullptr,std::fclose);
            std::vector<uint8_t> tile(224*332*3);
            if(!art || std::fread(tile.data(),1,tile.size(),art.get())!=tile.size() || std::fgetc(art.get())!=EOF)
                throw std::runtime_error("missing or invalid sight tile");
            const unsigned step=panel?2:1;
            for(unsigned y=0;y<332;y+=step)for(unsigned x=0;x<224;x+=step){
                auto dst=&pixels[(((2560+y)/step)*s.side+(4+x)/step)*4];
                for(unsigned c=0;c<3;c++){
                    unsigned sum=0;
                    for(unsigned v=0;v<step;v++)for(unsigned u=0;u<step;u++)sum+=tile[((y+v)*224+x+u)*3+c];
                    dst[c]=uint8_t((sum+step*step/2)/(step*step));
                }
            }
            std::fprintf(stderr,"study sight=%ux%u alpha=preserved\n",224/step,332/step);
        }
#ifdef RD_M16_STUDY
        if(body && i==0)bodySheet.prepare(pixels,wear);
        // Oblique surfaces and recoil sample smaller levels of the arm atlas.
        if(palm && i==1)body_study::glove(pixels);
        if(cuff && i==1)wear_study::sleeve(pixels);
#endif
        auto end=std::chrono::steady_clock::now();
        s.crc=checksum(pixels);
        if(std::fseek(file.get(),0,SEEK_END) || std::ftell(file.get())<0)throw std::runtime_error("seek");
        s.offset=unsigned(std::ftell(file.get()));
        if(std::fwrite(pixels.data(),1,pixels.size(),file.get())!=pixels.size() || std::fflush(file.get()))
            throw std::runtime_error("study cache write");
        ready[i]=true;
        std::fprintf(stderr,"study atlas=%u side=%u filterUs=%lld\n",i,s.side,
            (long long)std::chrono::duration_cast<std::chrono::microseconds>(end-start).count());
    }
};
