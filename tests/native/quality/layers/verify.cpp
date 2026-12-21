#include "boundary.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace layers;
namespace fs=std::filesystem;
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static Probe observe(std::string_view word,unsigned* proposals=nullptr){
    Probe p;
    for(char op:word)if(p.push(op)&&proposals)++*proposals;
    return p;
}
static void synthetic(){
    check(observe("CWWTTUU").candidate()==5,"depth-tested effects");
    check(observe("CWWZUU").candidate()==4,"depth clear");
    check(observe("CWUZUU").candidate()==2,"multi-part overlay");
    for(auto seq:{"","CU","CWT","CWUWT","CWUCU","CWUFX","FCWU","CWP","CWXU","UWU","CWUTU","CWTUP"})
        check(!observe(seq).candidate(),"ambiguous sequence");
    // Identical abstract observations can require different decisions:
    // an untested blended quad may be text, an environmental effect or a menu.
    const auto p=observe("CWWTUU");
    check(p.candidate()==4,"provisional cut");
    const Surface now{1,23,1,432,960};
    const Evidence trusted{now,now,4,true,now};
    check(canComposite(p,now,trusted),"valid explicit evidence rejected");
    auto e=trusted;e.hostConfirmedBoundary=false;
    check(!canComposite(p,now,e),"inferred a semantic boundary from state");
    e=trusted;e.coverage.reset();check(!canComposite(p,now,e),"missing coverage");
    e=trusted;e.capturedAt++;check(!canComposite(p,now,e),"late capture");
    for(int layer=0;layer<3;++layer)for(int field=0;field<5;++field){
        auto stale=trusted;
        auto& v=layer==0?stale.scene:layer==1?stale.final:*stale.coverage;
        switch(field){
        case 0:v.frame--;break;
        case 1:v.grid++;break;
        case 2:v.h--;break;
        case 3:v.w++;break;
        case 4:v.epoch++;break;
        }
        check(!canComposite(p,now,stale),"surface mismatch");
    }
    check(!canComposite(observe("CWWTUUW"),now,trusted),"late scene draw");
    // Exhaustively compare the online automaton with a separate offline
    // specification for all words up to six events over the reduced alphabet.
    unsigned checked=0;
    auto visit=[&](auto&& self,std::string word)->void{
        std::optional<size_t> expected;
        auto u=word.find('U');
        if(word.starts_with("CW")&&u!=word.npos&&word.find_first_not_of("WTZ",1)==u&&
           word.find_first_not_of("UZ",u)==word.npos)expected=u;
        check(observe(word).candidate()==expected,"grammar mismatch");++checked;
        if(word.size()<6)for(char c:std::string_view("CWZTUFPX"))self(self,word+c);
    };
    visit(visit,"");
    std::printf("PASS grammar=%u provenance=15 missing/late/unconfirmed=blocked\n",checked);
}
static std::vector<char> read(const fs::path& path){
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    check(f&&f.tellg()==1218*560*4,"capture missing or wrong size");
    std::vector<char> bytes(1218*560*4);
    check(bool(f.seekg(0).read(bytes.data(),bytes.size())),"short capture");
    return bytes;
}
// A scissor rectangle bounds writes for all primitives. A viewport alone
// need not bound point sprites or wide lines. Measure both, trust only clip.
static void bounds(const fs::path& dir,unsigned n,size_t cut,std::string_view word,
                   const std::vector<char>& scene,const std::vector<char>& final){
    std::ifstream in(dir/"run.log");
    std::string row;
    constexpr int w=1218,h=560;
    std::vector<unsigned char> covered(w*h);
    unsigned draws=0;
    while(std::getline(in,row)){
        if(!row.starts_with("BOUND "))continue;
        unsigned frame;
        size_t index;
        int64_t vx,vy,vw,vh,x,y,sx,sy;
        std::istringstream fields(row.substr(6));
        check(bool(fields>>frame>>index>>vx>>vy>>vw>>vh>>x>>y>>sx>>sy),"bounds record");
        if(frame!=n||index<cut)continue;
        check(index<word.size()&&word[index]=='U',"bound order");
        ++draws;
        for(int j=0;j<h;j++)if(j>=y&&j<y+sy)for(int i=0;i<w;i++)if(i>=x&&i<x+sx)
            covered[j*w+i]|=(i>=vx&&i<vx+vw&&j>=vy&&j<vy+vh)?3:1;
    }
    if(!draws){std::puts("SKIP bounds: legacy trace");return;}
    check(draws==std::count(word.begin()+cut,word.end(),'U'),"missing bounds");
    unsigned blocked=0,both=0,misses=0;
    for(size_t i=0;i<covered.size();i++){
        blocked+=covered[i]!=0;both+=covered[i]==3;
        if(!covered[i]&&!std::equal(scene.begin()+i*4,scene.begin()+i*4+4,final.begin()+i*4))++misses;
    }
    std::printf("bounds draws=%u clip=%u viewportAndClip=%u missed=%u remaining=%zu\n",
                draws,blocked,both,misses,covered.size()-blocked);
    check(!misses,"overlay outside scissor union");
}
static void replay(const fs::path& dir,const fs::path& ref){
    std::ifstream in(dir/"words.txt");
    unsigned n=0,proposals=0,candidates=0,early=0,late=0,untrusted=0;
    std::string row;
    while(std::getline(in,row)){
        const auto header="LAYERS "+std::to_string(++n)+" ";
        check(row.starts_with(header),"frame order");
        auto word=std::string_view(row).substr(header.size());
        auto p=observe(word,&proposals);
        auto cut=p.candidate();
        Surface now{1,n,1,1218,560};
        if(cut){
            ++candidates;
            if(n<=435)++early;
            if(n>=1951&&n<=2030)++late;
            untrusted+=canComposite(p,now,{now,now,*cut,false,std::nullopt});
        }
        if(n==330)check(!cut,"interleaved menu");
        if(n==2030){
            check(cut.has_value(),"missing courtyard candidate");
            auto get=[&](size_t i){return read(dir/("frame-2030-"+std::to_string(i)+".rgba"));};
            auto scene=get(*cut),final=get(word.size());
            check(scene==read(ref/"probe-scene.rgba"),"scene mismatch");
            check(final==read(ref/"probe-source.rgba"),"final mismatch");
            unsigned overlay=0;
            for(size_t i=0;i<scene.size();i+=4)
                overlay+=!std::equal(scene.begin()+i,scene.begin()+i+4,final.begin()+i);
            check(overlay>0,"empty overlay");
            bounds(dir,n,*cut,word,scene,final);
            std::printf("PASS frame=%u cut=%zu events=%zu overlay=%u scene/final exact\n",n,*cut,word.size(),overlay);
        }
    }
    check(n==2040&&untrusted==0,"frame count or unsafe composition");
    std::printf("frames=%u proposals=%u cancelled=%u candidates=%u opening_1_435=%u courtyard_1951_2030=%u enabled_without_host=%u\n",
                n,proposals,proposals-candidates,candidates,early,late,untrusted);
}
int main(int argc,char** argv)try{
    synthetic();
    if(argc==3)replay(argv[1],argv[2]);
    else check(argc==1,"usage: verify [capture-dir reference-dir]");
}catch(const std::exception& e){std::fprintf(stderr,"FAIL %s\n",e.what());return 1;}
