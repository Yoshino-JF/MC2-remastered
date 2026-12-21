#include <GLES2/gl2.h>
#include <array>
#include <cassert>
#include <cstdio>
#include <utility>

namespace fake {
static unsigned live=0,bound=0;
static GLenum error=0;
static bool fail=false;
static void gen(int n,GLuint* ids){for(int i=0;i<n;i++)ids[i]=++live;}
static void drop(int n,GLuint*){assert(live>=unsigned(n));live-=n;}
static void bind(GLenum,GLuint id){bound=id;}
static void upload(GLenum,size_t,const void*,GLenum){assert(bound);if(fail)error=GL_OUT_OF_MEMORY;}
static GLenum get(){return std::exchange(error,0);}
}
#define glDeleteBuffers fake::drop
#define glGenBuffers fake::gen
#define glBindBuffer fake::bind
#define glBufferData fake::upload
#define glGetError fake::get
#include "../../native/preview/mesh_cache.h"

int main(){
    MeshCache c;
    std::array<uint8_t,4096> v{};
    std::array<uint8_t,128> i{};
    auto query=[&](unsigned t){return c.find(t,42,v.data(),v.size(),i.data(),i.size());};
    for(unsigned t=1;t<=4;t++)for(int view=0;view<3;view++)assert(!query(t));
    assert(query(5) && fake::live==2 && !fake::bound && c.uploads==1);
    assert(query(6) && c.hits==1);
    v[123]++; // same key, size and cheap stamp, different vertex
    assert(!query(6) && !fake::live && !c.used && c.changes==1);
    for(unsigned t=7;t<10;t++)assert(!query(t));
    assert(query(10));
    i[33]++; // change outside the sampled ranges
    assert(!query(11) && !fake::live && !c.used && c.changes==2);
    for(unsigned t=12;t<15;t++)assert(!query(t));
    assert(query(15));
    c.sweep(500);
    assert(c.entries.empty() && !fake::live && !c.used);
    fake::fail=true;
    for(unsigned t=501;t<515;t++)assert(!query(t));
    assert(c.disabled && c.errors==1 && !fake::live && !fake::bound && !c.used);
    c.release();
    std::puts("PASS immutable mesh promotion, same-address mutations, aging and allocation failure");
}
