// Supply a single guest call in place of the timing-dependent campaign.
#include "../../native/preview/live.h"
#include "../../native/preview/glyph_atlas.h"
#include <GLES2/gl2.h>
#include <bit>
#include <cstdio>
#include <cstring>
#include <windows.h>

extern "C" uint32_t preview_gl(void*,const uint8_t*,size_t,uint8_t*,const uint32_t*);
extern "C" int rd_preview(const uint8_t*,size_t,const uint8_t*,size_t,void* ctx,uint32_t,char* log,size_t cap){
    constexpr uint8_t name[]="glBlendColor";
    constexpr float rgba[]={0.125f,0.25f,0.5f,0.75f};
    uint32_t args[12]{};
    for(int i=0;i<4;i++)args[i]=std::bit_cast<uint32_t>(rgba[i]);
    preview_gl(ctx,name,sizeof(name)-1,nullptr,args);
    GLfloat actual[4]{};
    glGetFloatv(GL_BLEND_COLOR,actual);
    for(int i=0;i<4;i++)if(actual[i]!=rgba[i]){
        std::snprintf(log,cap,"blend channel %d: expected %g, got %g",i,rgba[i],actual[i]);
        return 1;
    }
    uint32_t memory[16]{};
    auto call=[&](const char* fn,uint32_t a=0,uint32_t b=0,uint32_t c=0,uint32_t d=0){
        uint32_t words[12]={a,b,c,d};
        preview_gl(ctx,reinterpret_cast<const uint8_t*>(fn),std::strlen(fn),reinterpret_cast<uint8_t*>(memory),words);
    };
    auto rect=[&](GLenum pname,int scale){
        GLint actual[4]{};
        glGetIntegerv(pname,actual);
        call("glGetIntegerv",pname,16);
        int values[4]={-3,19,287,129};
        for(int i=0;i<4;++i)if(actual[i]!=values[i]*scale || int(memory[i+4])!=values[i])return false;
        return true;
    };
    call("glViewport",uint32_t(-3),19,287,129);
    call("glScissor",uint32_t(-3),19,287,129);
    if(!rect(GL_VIEWPORT,2)||!rect(GL_SCISSOR_BOX,2))return 1;
    call("glGenFramebuffers",1,4);
    if(!memory[1])return 1;
    call("glBindFramebuffer",GL_FRAMEBUFFER,memory[1]);
    if(!rect(GL_VIEWPORT,1)||!rect(GL_SCISSOR_BOX,1))return 1;
    call("glBindFramebuffer",GL_FRAMEBUFFER,0);
    if(!rect(GL_VIEWPORT,2)||!rect(GL_SCISSOR_BOX,2))return 1;
    call("glBindFramebuffer",GL_FRAMEBUFFER,memory[1]);
    call("glDeleteFramebuffers",1,4);
    if(!rect(GL_VIEWPORT,2)||!rect(GL_SCISSOR_BOX,2))return 1;
    return glGetError()!=GL_NO_ERROR;
}

int main(){
    GlyphAtlas partial,full;
    std::vector<uint8_t> pixels(GlyphAtlas::W*GlyphAtlas::H,255);
    auto changed=partial.update(pixels.data(),0,0,1024,512,1024);
    if(changed.start || changed.end!=1024 ||
       !std::all_of(partial.alpha.begin(),partial.alpha.end(),[](uint8_t v){return v==255;}))return 3;
    if(partial.update(pixels.data(),0,0,1024,512,1024).end)return 4;
    for(int y=100;y<108;y++)std::memset(pixels.data()+y*1024+511,0,5);
    changed=partial.update(pixels.data()+100*1024+511,511,100,5,8,1024);
    full.update(pixels.data(),0,0,1024,512,1024);
    if(changed.start!=196 || changed.end!=220 || partial.alpha!=full.alpha)return 5;
    std::puts("PASS glyph coverage, white strokes, incremental updates and padding");
    HWND window=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,1600,960,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window)return 2;
    Live live{window,nullptr,nullptr};
    live.width=1600;live.height=960;
    char report[512]{};
    int rc=render_session(nullptr,0,nullptr,0,0,nullptr,0,report,sizeof report,&live);
    DestroyWindow(window);
    std::puts(rc?report:"PASS blend, 2x viewport/scissor, FBO rebind, deletion and logical queries");
    return rc;
}
