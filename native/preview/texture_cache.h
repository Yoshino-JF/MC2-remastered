#pragma once
#include "texture_scale.h"
#include "texture_pack.h"
#include <filesystem>
#include <memory>

// One writer per private directory. Only source pixels and sampling decisions
// affect the result. No GL names, asset paths, game IDs or mesh fingerprints.
namespace texture_cache {
namespace fs=std::filesystem;
using Bytes=std::vector<uint8_t>;
struct Source {
    unsigned w=0,h=0;
    Bytes rgba;
    bool copy(const uint8_t* data,unsigned width,unsigned height,unsigned stride,unsigned channels){
        if(!data || (channels!=3 && channels!=4) || width<128 || height<128 ||
           width>1024 || height>1024 || stride<width*channels)return false;
        w=width;h=height;
        rgba.resize(size_t(w)*h*4);
        unsigned normalLike=0;
        bool varied=false;
        for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
            auto p=data+size_t(y)*stride+x*channels;
            if(channels==4 && p[3]!=255)return false;
            auto dst=rgba.data()+4*(y*w+x);
            dst[0]=p[0];dst[1]=p[1];dst[2]=p[2];dst[3]=255;
            varied|=p[0]!=rgba[0]||p[1]!=rgba[1]||p[2]!=rgba[2];
            normalLike+=p[2]>205 && std::abs(int(p[0])-128)<78 && std::abs(int(p[1])-128)<78;
        }
        return varied && normalLike*10<w*h*9;
    }
};
struct Cache {
    fs::path root;
    uint64_t limit=256ull<<20;
    unsigned hits=0,built=0,bad=0,writes=0,skipped=0;
    explicit Cache(const fs::path& base):root(base){}
    using Header=std::array<uint64_t,5>;
    // No lengths from disk are ever used to allocate or upload.
    static uint64_t digest(const Bytes& data){
        return texelFingerprint(data.data(),unsigned(data.size()),1,unsigned(data.size()));
    }
    static bool load(FILE* f,Header key,Bytes& pixels){
        Header header{};
        if(std::fread(header.data(),1,sizeof header,f)!=sizeof header)return false;
        key.back()=header.back();
        return key==header && std::fread(pixels.data(),1,pixels.size(),f)==pixels.size() &&
               std::fgetc(f)==EOF && !std::ferror(f) && digest(pixels)==header.back();
    }
    bool fits(const fs::path& dest,uint64_t bytes)const{
        std::error_code ec;
        for(fs::directory_iterator it(root,ec),end; !ec && it!=end; it.increment(ec)){
            if(it->path()==dest || it->path().extension()!=".rdtc")continue;
            auto size=it->file_size(ec);
            if(ec || bytes>limit || size>limit-bytes)return false;
            bytes+=size;
        }
        return !ec && bytes<=limit;
    }
    bool store(const fs::path& dest,const Header& header,const Bytes& pixels){
        if(!fits(dest,pixels.size()+sizeof header))return false;
        auto temp=dest;
        temp+=".tmp";
        FILE* f=std::fopen(temp.string().c_str(),"wb");
        if(!f)return false;
        bool ok=std::fwrite(header.data(),1,sizeof header,f)==sizeof header &&
                std::fwrite(pixels.data(),1,pixels.size(),f)==pixels.size();
        ok=std::fclose(f)==0 && ok;
        std::error_code ec;
        if(ok)fs::rename(temp,dest,ec);
        if(ok && !ec)return true;
        fs::remove(temp,ec);
        return false;
    }
    Bytes get(const Source& src,bool repeatX,bool repeatY){
        // Bump v1 whenever the pixel algorithm or layout changes.
        Header key={0x5244544300010002ull,(uint64_t(src.w)<<32)|src.h,
                    unsigned(repeatX)+2u*repeatY,digest(src.rgba),0};
        char name[96];
        std::snprintf(name,sizeof name,"edge2-v1-%ux%u-%u-%016llx.rdtc",src.w,src.h,
                      unsigned(key[2]),(unsigned long long)key[3]);
        auto file=root/name;
        Bytes result;
        if(auto f=std::unique_ptr<FILE,decltype(&std::fclose)>(std::fopen(file.string().c_str(),"rb"),std::fclose)){
            result.resize(src.rgba.size()*4);
            if(load(f.get(),key,result)){++hits;return result;}
            ++bad;
        }
        result=texture_scale::scaleRect(src.rgba.data(),src.w,src.h,src.w*4,2,false,true,repeatX,repeatY);
        ++built;
        key.back()=digest(result);
        if(store(file,key,result))++writes;else ++skipped;
        return result;
    }
};
}
