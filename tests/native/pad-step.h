#pragma once
// Optional desktop-only checkpoints between input packets. The player's
// profile is never used as a command path. Only read game pixels; no game hooks.
#include <chrono>
#include <string>
#include <sstream>
#include <thread>
#include <fstream>
#include <vector>
#include <GLES2/gl2.h>

struct PadStep {
    bool stopped=false;
    static inline bool failed=false;
    explicit PadStep(unsigned firstFrame):until(firstFrame){}
    unsigned until;
    std::string gestures;
    bool next(const char* dir,unsigned frame,unsigned limit,const char*& stream){
        if(frame==until){
            unsigned w=0,h=0;
            const char* size=std::getenv("RD_TEST_SIZE");
            if(!size || std::sscanf(size,"%ux%u",&w,&h)!=2 || !validSurface(w,h))return false;
            std::string base=std::string(dir)+"/step-"+std::to_string(frame);
            std::vector<unsigned char> rgba(size_t(w)*h*4);
            GLint old=0;
            glGetIntegerv(GL_FRAMEBUFFER_BINDING,&old);
            glBindFramebuffer(GL_FRAMEBUFFER,0);
            glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
            glBindFramebuffer(GL_FRAMEBUFFER,old);
            if(glGetError()!=GL_NO_ERROR)return false;
            std::ofstream file(base+".bin",std::ios::binary);
            for(unsigned y=h;y>0;y--){
                auto row=rgba.data()+size_t(y-1)*w*4;
                for(unsigned x=0;x<w;x++){
                    std::swap(row[4*x],row[4*x+2]);
                    row[4*x+3]=255;
                }
                file.write(reinterpret_cast<char*>(row),w*4);
            }
            file.close();
            if(!file)return false;
            std::fprintf(stderr,"STEP ready %u\n",frame);
            std::fflush(stderr);
            auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(150);
            for(;;){
                std::ifstream input(base+".txt");
                std::string command;
                if(std::getline(input,command) && command.ends_with("!")){
                    command.pop_back();
                    if(command=="stop"){
                        stopped=true;
                        std::fprintf(stderr,"STEP stop %u\n",frame);
                        return false;
                    }
                    std::istringstream words(command);
                    std::string extra;
                    if(!(words>>until>>gestures) || words>>extra || until<=frame || until>limit)return false;
                    if(gestures=="-")gestures.clear();
                    unsigned last=frame,mask=0;
                    const char* p=gestures.c_str();
                    while(*p){
                        unsigned tick,slot,action,x,y;
                        int n=0;
                        if(std::sscanf(p,"%u,%u,%u,%u,%u;%n",&tick,&slot,&action,&x,&y,&n)!=5 ||
                           n<=0 || tick<last || tick>=until || slot>1 || action<1 || action>3 || x>=800 || y>=480)return false;
                        if(tick!=last)mask=0;
                        if(mask & (1u<<slot))return false;
                        mask|=1u<<slot;
                        last=tick;p+=n;
                    }
                    break;
                }
                if(std::chrono::steady_clock::now()>=deadline){
                    std::fprintf(stderr,"STEP timed out %u\n",frame);
                    return false;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        }
        stream=gestures.c_str();
        return true;
    }
};
