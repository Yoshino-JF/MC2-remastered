#pragma once
#include <GLES2/gl2.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <unordered_map>

// One owner, one EGL context. Guest addresses only select a candidate. The
// bytes in the command snapshot are authoritative, even on the second replay.
struct MeshCache {
    static constexpr size_t budget=32u<<20, maxEntries=512;
    struct Entry {
        GLuint ids[2]{};
        std::unique_ptr<uint8_t[]> mirror;
        size_t vsize=0,isize=0;
        uint64_t sample=0;
        unsigned seen=0,stableTicks=0;
    };
    std::unordered_map<uint64_t,Entry> entries;
    size_t used=0;
    unsigned hits=0,uploads=0,changes=0,rejected=0,errors=0,lastSweep=0;
    uint64_t saved=0;
    bool disabled=false;
    void discard(Entry& e){
        if(e.ids[0] || e.ids[1])glDeleteBuffers(2,e.ids);
        if(e.mirror)used-=e.vsize+e.isize;
        e=Entry{};
    }
    void release(){
        for(auto& p:entries)discard(p.second);
        entries.clear();
    }
    void sweep(unsigned tick){
        if(tick-lastSweep<120)return;
        lastSweep=tick;
        for(auto it=entries.begin();it!=entries.end();){
            if(tick-it->second.seen<=360){++it;continue;}
            discard(it->second);it=entries.erase(it);
        }
    }
    static uint64_t stamp(const uint8_t* data,size_t n){
        uint64_t h=n;
        for(size_t pos:{size_t(0),n/2-4,n-8}){
            uint64_t v;std::memcpy(&v,data+pos,8);h=h*1000003u+v;
        }
        return h;
    }
    const Entry* find(unsigned tick,uint64_t key,const uint8_t* v,size_t nv,const uint8_t* idx,size_t ni){
        if(disabled || nv<16 || ni<16 || nv+ni<4096 || nv+ni>(2u<<20))return nullptr;
        sweep(tick);
        auto it=entries.find(key);
        if(it==entries.end()){
            if(entries.size()>=maxEntries)return nullptr;
            it=entries.try_emplace(key).first;
        }
        auto& e=it->second;
        const auto tag=stamp(v,nv)^stamp(idx,ni);
        const unsigned previous=e.seen;
        e.seen=tick;
        if(!e.mirror){
            const bool candidate=previous && previous!=tick && e.sample==tag;
            e.sample=tag;
            if(!candidate || nv+ni>budget-used)return nullptr;
            e.mirror.reset(new(std::nothrow) uint8_t[nv+ni]);
            if(!e.mirror){++errors;disabled=true;return nullptr;}
            std::memcpy(e.mirror.get(),v,nv);std::memcpy(e.mirror.get()+nv,idx,ni);
            e.vsize=nv;e.isize=ni;used+=nv+ni;
            return nullptr;
        }
        if(e.vsize!=nv || e.isize!=ni || e.sample!=tag ||
           std::memcmp(e.mirror.get(),v,nv) || std::memcmp(e.mirror.get()+nv,idx,ni)){
            if(e.ids[0])++changes;else ++rejected;
            discard(e);
            e.seen=tick;e.sample=tag;
            return nullptr;
        }
        if(e.ids[0]){
            ++hits;saved+=nv+ni;
            return &e;
        }
        // Count distinct simulation steps only. A replayed fractional view
        // cannot confirm that the game left this mesh unchanged.
        if(previous==tick || ++e.stableTicks<3)return nullptr;
        if(glGetError()!=GL_NO_ERROR)throw std::runtime_error("GLES error before mesh upload");
        glGenBuffers(2,e.ids);
        if(e.ids[0] && e.ids[1]){
            glBindBuffer(GL_ARRAY_BUFFER,e.ids[0]);
            glBufferData(GL_ARRAY_BUFFER,nv,v,GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,e.ids[1]);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER,ni,idx,GL_STATIC_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER,0);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
        }
        if(glGetError()!=GL_NO_ERROR || !e.ids[0] || !e.ids[1]){
            discard(e);++errors;disabled=true;return nullptr;
        }
        ++uploads;
        return &e;
    }
    std::string report()const{
        return "\nmesh hits="+std::to_string(hits)+" uploads="+std::to_string(uploads)+
            " mirrorKiB="+std::to_string(used>>10)+" reusedKiB="+std::to_string(saved>>10)+
            " changed="+std::to_string(changes)+" rejected="+std::to_string(rejected)+" errors="+std::to_string(errors);
    }
};
