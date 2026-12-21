#pragma once
// Lab-only observer. No GL writes, texture identifiers, shader fingerprints,
// viewport coordinates or depth intervals. The output is one word per frame.
struct LayerTrace {
    unsigned frame=1; // screen.rs increments before invoking preview_finish.
    std::string word;
    bool sample()const{return frame==330||frame==2030;}
    unsigned captures=0;
    void snapshot(unsigned index,int w,int h){
        if(!sample()||captures>=24)return;
        ++captures;
        std::vector<unsigned char> pixels(size_t(w)*h*4);
        glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        char name[64];
        std::snprintf(name,sizeof name,"/frame-%u-%u.rgba",frame,index);
        auto file=std::string(std::getenv("RD_LAYER_OUTPUT"))+name;
        FILE* fp=std::fopen(file.c_str(),"wb");
        if(!fp)throw std::runtime_error("probe output");
        const auto size=std::fwrite(pixels.data(),1,pixels.size(),fp);
        if(std::fclose(fp)||size!=pixels.size()||glGetError())throw std::runtime_error("probe readback");
    }
    void before(std::string_view fn,const uint32_t* a,GLuint target,int w,int h){
        char kind=0;
        if(target||(fn=="glBindFramebuffer"&&a[1])){
            if(word.empty()||word.back()!='F')word+='F';
            return;
        }
        if(fn=="glClear"){
            if(a[0]&GL_COLOR_BUFFER_BIT)kind='C';
            else if(a[0]&GL_DEPTH_BUFFER_BIT)kind='Z';
            else kind='X';
        }else if(fn=="glDrawArrays"||fn=="glDrawElements"){
            GLboolean write=0;
            glGetBooleanv(GL_DEPTH_WRITEMASK,&write);
            bool blend=glIsEnabled(GL_BLEND);
            if(glIsEnabled(GL_DEPTH_TEST))kind=write&&!blend?'W':'T';
            else kind=blend?'U':'P';
            // Conservative raster bounds for an untested blended draw.
            // No video readback or stencil writes are needed to obtain these.
            if(sample()&&kind=='U'){
                GLint viewport[4],clip[4]={0,0,w,h};
                glGetIntegerv(GL_VIEWPORT,viewport);
                if(glIsEnabled(GL_SCISSOR_TEST))glGetIntegerv(GL_SCISSOR_BOX,clip);
                std::fprintf(stderr,"BOUND %u %zu %d %d %d %d %d %d %d %d\n",
                    frame,word.size(),viewport[0],viewport[1],viewport[2],viewport[3],
                    clip[0],clip[1],clip[2],clip[3]);
            }
        }else if(fn=="glCopyTexImage2D"||fn=="glCopyTexSubImage2D")kind='X';
        if(!kind)return;
        if(sample()&&(word.empty()||word.back()!=kind))snapshot(unsigned(word.size()),w,h);
        word+=kind;
    }
    void finish(unsigned n,GLuint target,int w,int h){
        if(n!=frame)throw std::runtime_error("trace clock drift");
        if(sample()&&!target)snapshot(unsigned(word.size()),w,h);
        std::fprintf(stderr,"LAYERS %u %s\n",frame,word.c_str());
        word.clear();captures=0;++frame;
    }
};
