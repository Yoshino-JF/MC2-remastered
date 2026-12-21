#pragma once
// GL upload metadata, shared by the direct renderer and the lab sampler.
// Include after GLES2, string_view, algorithm and unordered_map.
struct TextureInputs {
    static constexpr GLenum AF=0x84FE,MAX_AF=0x84FF;
    struct Image {
        unsigned w=0,h=0,format=0,levels=0;
        bool dynamic=false,generated=false;
        bool suitable()const{
            if(dynamic || (format!=GL_RGBA && format!=GL_RGB) || w<128 || h<128)return false;
            if(generated)return true;
            unsigned mask=1;
            for(unsigned size=std::max(w,h);size>1;size>>=1)mask=2*mask+1;
            return (levels&mask)==mask;
        }
    };
    std::unordered_map<GLuint,Image> images;
    static bool extension(std::string_view names,std::string_view key){
        for(size_t p=0;(p=names.find(key,p))!=names.npos;p+=key.size())
            if((!p||names[p-1]==' ')&&(p+key.size()==names.size()||names[p+key.size()]==' '))return true;
        return false;
    }
    void upload(std::string_view fn,const uint32_t* a){
        if(fn=="glFramebufferTexture2D"){
            if(a[3])images[a[3]].dynamic=true;
            return;
        }
        if(fn!="glTexImage2D"&&fn!="glTexSubImage2D"&&fn!="glCopyTexImage2D"&&
           fn!="glCopyTexSubImage2D"&&fn!="glGenerateMipmap")return;
        if(a[0]!=GL_TEXTURE_2D)return;
        GLint key=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&key);
        if(!key)return;
        auto& t=images[key];
        if(fn=="glGenerateMipmap"){t.generated=true;return;}
        if(fn!="glTexImage2D"){t.dynamic=true;return;}
        if(a[1]==0){
            bool reused=t.w||t.dynamic;
            t={a[3],a[4],a[6],1u,!a[8]||reused,false};
        }else if(a[1]<16 && a[8] && t.format==a[6] &&
                 std::max(1u,t.w>>a[1])==a[3] && std::max(1u,t.h>>a[1])==a[4]){
            t.levels|=1u<<a[1];
        }else t.dynamic=true;
    }
    void erase(const GLuint* ids,unsigned n){for(unsigned i=0;i<n;i++)images.erase(ids[i]);}
};
