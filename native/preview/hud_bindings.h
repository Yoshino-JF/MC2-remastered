#pragma once
#include <cstdint>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

// One per GL context. TexturePack owns the active unit and unit zero.
// Nonzero units are needed only for writes to an image bound elsewhere.
struct HudBindings {
    // This sample can only rule an image out. Acceptance still requires
    // the full fingerprint over every unpadded row of the 2048-square atlas.
    static constexpr uint64_t atlasHint=0x3d34fec7d38b6a8eull;
    static constexpr uint64_t atlas=0x3f93fd13d50c77f6ull;
    static constexpr int unknown=-2;
    struct Attributes {int vertex=unknown,uv=unknown;};
    std::unordered_map<unsigned,Attributes> locations;
    std::unordered_map<unsigned,unsigned> other;
    std::unordered_set<unsigned> atlases;
    unsigned current=0;

    void bind(unsigned unit,unsigned texture){
        if(unit)other[unit]=texture;
    }
    unsigned bound(unsigned unit,unsigned unitZero)const{
        if(!unit)return unitZero;
        auto it=other.find(unit);
        return it==other.end()?0:it->second;
    }
    void erase(unsigned texture){
        atlases.erase(texture);
        for(auto& entry:other)if(entry.second==texture)entry.second=0;
    }
    void replace(unsigned texture,bool matches){
        if(texture && matches)atlases.insert(texture);
        else atlases.erase(texture);
    }
    bool matches(unsigned texture)const{
        return texture && !atlases.empty() && atlases.contains(texture);
    }
    void invalidate(unsigned program){locations.erase(program);}
    void note(unsigned program,std::string_view name,int location){
        if(name=="Vertex")locations[program].vertex=location;
        if(name=="TexCoord0")locations[program].uv=location;
    }
    template<class Lookup> Attributes resolve(Lookup lookup){
        if(!current)return {-1,-1};
        auto& pair=locations[current];
        if(pair.vertex==unknown)pair.vertex=lookup(current,"Vertex");
        if(pair.uv==unknown)pair.uv=lookup(current,"TexCoord0");
        return pair;
    }
};
