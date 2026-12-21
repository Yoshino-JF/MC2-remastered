// stb_vorbis 1.25, nothings/stb 21866938dc8288aec83f31bb02e655a0d3847cd7.
// Only SHA-256 checked, read-only game cache entries reach the decoder.
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "vendor/stb_vorbis.c"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>
#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#endif

namespace {
constexpr int rate=48000;
// 22050/48000 = 147/320 and 44100/48000 = 294/320. These two rates
// and 48 kHz cover the verified pack. A shared phase table avoids both
// coefficient generation in the callback and fractional position drift.
constexpr int phases=320,taps=32;
using Kernel=std::array<float,taps>;
const Kernel& kernel(int phase){
    static const auto table=[]{
        std::array<Kernel,phases> bank{};
        constexpr double pi=3.14159265358979323846;
        for(int p=0;p<phases;++p){
            double sum=0;
            for(int j=0;j<taps;++j){
                double x=j-15-double(p)/phases;
                double window=.42+.5*std::cos(pi*x/16)+.08*std::cos(pi*x/8);
                double w=window*(x==0?1.:std::sin(pi*x)/(pi*x));
                bank[p][j]=float(w);sum+=w;
            }
            for(float& w:bank[p])w=float(w/sum);
        }
        return bank;
    }();
    return table[phase];
}
using Samples=std::unique_ptr<short,decltype(&free)>;
// Runs with the mixer lock released, before publishing a clip. The output
// remains interleaved 16-bit PCM and is charged at its converted size.
bool convert(Samples& pcm,int& count,int channels,int hz){
    if(hz==rate)return true;
    if(hz!=22050 && hz!=44100)return false;
    const int step=hz/150;
    const int64_t frames=(int64_t(count)*phases+step-1)/step;
    if(frames>INT32_MAX/2)return false;
    Samples out(static_cast<short*>(malloc(size_t(frames)*channels*sizeof(short))),free);
    if(!out)return false;
    for(int i=0,base=0,p=0;i<frames;++i){
        const auto& w=kernel(p);
        int first=base-15;
        float left=0,right=0;
        if(first>=0 && first+taps<=count && channels==1){
            const auto* src=pcm.get()+first;
            for(int j=0;j<taps;++j)left+=w[j]*src[j];
        }else{
            for(int j=std::max(0,-first);j<std::min(taps,count-first);++j){
                auto* src=pcm.get()+(first+j)*channels;
                left+=w[j]*src[0];
                if(channels==2)right+=w[j]*src[1];
            }
        }
        auto quantize=[](float v){return short(std::lrintf(std::clamp(v,-32768.f,32767.f)));};
        out.get()[i*channels]=quantize(left);
        if(channels==2)out.get()[i*2+1]=quantize(right);
        p+=step;
        if(p>=phases){p-=phases;++base;}
    }
    pcm=std::move(out);count=int(frames);
    return true;
}
struct Clip {
    const unsigned char* bytes;
    int size, channels=0, hz=0, count=0, duration=0;
    bool queued=false, failed=false;
    uint64_t used=0;
    Samples pcm{nullptr,free};
    Clip(const unsigned char* p,int len):bytes(p),size(len) {
        // Read duration before background decoding finishes. Vorbis granules are PCM frames.
        if(len<44)return;
        uint32_t sampleRate=0;
        memcpy(&sampleRate,p+40,4);
        for(int i=len-27;i>=0 && i>=len-65536;--i){
            if(memcmp(p+i,"OggS",4)==0 && (p[i+5]&4) && sampleRate){
                uint64_t frames=0;
                memcpy(&frames,p+i+6,8);
                duration=int(frames*1000/sampleRate);
                break;
            }
        }
    }
};
struct Voice {
    Clip* clip=nullptr;
    int pos=0;
    float gain=1;
    bool playing=false,paused=false,loop=false;
};
struct Mixer {
    std::mutex mutex;
    std::condition_variable ready;
    std::unordered_map<const unsigned char*,std::unique_ptr<Clip>> clips;
    std::unordered_map<int,Voice> voices;
    std::deque<Clip*> jobs;
    std::thread worker;
    bool closing=false,suspended=false;
    float music=1,fx=1;
    uint64_t used=0,cacheBytes=0,nonzero=0;
    unsigned played=0,decoded=0,errors=0,miss=0;
    std::atomic<int> device{0};
#ifdef __ANDROID__
    AAudioStream* stream=nullptr;
    static aaudio_data_callback_result_t callback(AAudioStream*,void* arg,void* dst,int32_t frames){
        auto& self=*static_cast<Mixer*>(arg);
        auto out=static_cast<float*>(dst);
        std::fill_n(out,frames*2,0.f);
        std::unique_lock<std::mutex> guard(self.mutex,std::try_to_lock);
        if(guard)self.mix(out,frames);
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    static void disconnected(AAudioStream*,void* arg,aaudio_result_t error){
        static_cast<Mixer*>(arg)->device.store(error);
    }
    void open(){
        AAudioStreamBuilder* b=nullptr;
        auto rc=AAudio_createStreamBuilder(&b);
        if(rc!=AAUDIO_OK){device=rc;return;}
        AAudioStreamBuilder_setDirection(b,AAUDIO_DIRECTION_OUTPUT);
        AAudioStreamBuilder_setUsage(b,AAUDIO_USAGE_GAME);
        AAudioStreamBuilder_setFormat(b,AAUDIO_FORMAT_PCM_FLOAT);
        AAudioStreamBuilder_setChannelCount(b,2);
        AAudioStreamBuilder_setSampleRate(b,rate);
        AAudioStreamBuilder_setPerformanceMode(b,AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
        AAudioStreamBuilder_setDataCallback(b,callback,this);
        AAudioStreamBuilder_setErrorCallback(b,disconnected,this);
        rc=AAudioStreamBuilder_openStream(b,&stream);
        AAudioStreamBuilder_delete(b);
        if(rc==AAUDIO_OK)rc=AAudioStream_requestStart(stream);
        device=rc==AAUDIO_OK?1:rc;
    }
    Mixer(){
        worker=std::thread([this]{
            std::unique_lock<std::mutex> lock(mutex);
            while(true){
                ready.wait(lock,[&]{return closing||!jobs.empty();});
                if(closing)return;
                Clip* c=jobs.front();jobs.pop_front();
                decode(*c,lock);
            }
        });
        open();
    }
    void closeOutput(){
        if(stream){AAudioStream_requestStop(stream);AAudioStream_close(stream);stream=nullptr;}
        device=0;
    }
    ~Mixer(){
        closeOutput();
        {std::lock_guard<std::mutex> lock(mutex);closing=true;}
        ready.notify_one();
        worker.join(); // cache mapping is owned by the synchronous session
    }
#endif
    void decode(Clip& c,std::unique_lock<std::mutex>& lock){
        lock.unlock();
        short* data=nullptr;
        int channels=0,hz=0;
        int n=stb_vorbis_decode_memory(c.bytes,c.size,&channels,&hz,&data);
        Samples pcm(data,free);
        bool ok=pcm && n>0 && (channels==1 || channels==2) && hz>0;
        int duration=ok?int(int64_t(n)*1000/hz):0;
        if(ok)ok=convert(pcm,n,channels,hz);
        lock.lock();
        c.queued=false;
        if(!ok){
            c.failed=true;++errors;
            for(auto& [id,v]:voices)if(v.clip==&c)v.playing=false;
            return;
        }
        c.channels=channels;c.hz=rate;c.count=n;c.duration=duration;
        c.pcm=std::move(pcm);++decoded;
        cacheBytes+=uint64_t(n)*channels*2;
        // Evict only inactive sample buffers. Channel metadata stays addressable.
        while(cacheBytes>64*1024*1024){
            Clip* victim=nullptr;
            for(auto& [ptr,h]:clips){
                if(!h->pcm || h.get()==&c || (victim && victim->used<=h->used))continue;
                bool playing=false;
                for(auto& [id,v]:voices)if(v.clip==h.get() && v.playing){playing=true;break;}
                if(!playing)victim=h.get();
            }
            if(!victim)break;
            cacheBytes-=uint64_t(victim->count)*victim->channels*2;
            victim->pcm.reset();
        }
    }
    void schedule(Clip& c,bool urgent,std::unique_lock<std::mutex>& lock){
        c.used=++used;
        if(c.pcm || c.failed)return;
#ifdef __ANDROID__
        if(c.queued){
            if(!urgent)return;
            auto it=std::find(jobs.begin(),jobs.end(),&c);
            if(it==jobs.end())return; // already decoding
            jobs.erase(it);
        }
        c.queued=true;
        if(urgent)jobs.push_front(&c);else jobs.push_back(&c);
        ready.notify_one();
#else
        decode(c,lock);
#endif
    }
    void mix(float* out,int frames){
        if(suspended)return;
        for(auto& [id,v]:voices){
            if(!v.playing || v.paused || !v.clip || !v.clip->pcm)continue;
            auto& c=*v.clip;
            const float scale=(id<0?music:fx)*v.gain/32768.f;
            for(int i=0;i<frames;++i){
                const short* sample=c.pcm.get()+v.pos*c.channels;
                out[2*i]+=sample[0]*scale;
                out[2*i+1]+=sample[c.channels-1]*scale;
                if(++v.pos==c.count){
                    v.pos=0;
                    if(!v.loop){v.playing=false;break;}
                }
            }
        }
        for(int i=0;i<2*frames;i++){
            out[i]=std::clamp(out[i],-1.f,1.f);
            if(std::abs(out[i])>0.00001f)++nonzero;
        }
    }
    int command(const char* op,int index,int arg,float gain,const unsigned char* bytes,int len){
        std::unique_lock<std::mutex> lock(mutex);
        auto is=[&](const char* s){return strcmp(op,s)==0;};
        bool song=strstr(op,"Music")!=nullptr;
        int id=song?~index:index;
        if(is("stopAllSounds")||is("pauseAllSound")||is("pauseAllSounds")||is("resumeAllSound")||is("resumeAllSounds")){
            for(auto& [k,v]:voices){
                if(is("stopAllSounds")){if((k<0 && index!=4)||(k>=0 && index!=2))v.playing=false;}
                else if(v.playing)v.paused=op[0]=='p';
            }
            return 0;
        }
        if(is("setVolume")){
            if(index==-1)music=gain;else if(index==-2)fx=gain;
            else if(voices.count(index))voices[index].gain=gain;
            return 0;
        }
        if(index<0 || index>65535)return 0;
        if(is("unloadMusic")||is("unloadSound")){voices.erase(id);return 0;}
        auto& v=voices[id];
        bool play=is("playMusic")||is("playSound");
        if(bytes && len>0){
            auto& entry=clips[bytes];
            if(!entry)entry=std::make_unique<Clip>(bytes,len);
            if(v.clip!=entry.get()){v=Voice{};v.clip=entry.get();}
        }else if(is("loadSound")||is("loadSoundPool")||is("loadMusic")||is("playSound")){
            ++miss;v=Voice{};return 0;
        }
        if(!v.clip){if(play)++miss;return 0;}
        if(play || !strncmp(op,"load",4))schedule(*v.clip,play,lock);
        if(play && !v.clip->failed){
            if(song)for(auto& [k,other]:voices)if(k<0)other.playing=false;
            v.playing=true;v.pos=0;v.paused=false;v.loop=arg!=0;v.gain=gain;++played;
        }else if(is("stopMusic")||is("stopSound"))v.playing=false;
        else if(is("pauseMusic")||is("pauseSound"))v.paused=true;
        else if(is("resumeMusic")||is("resumeSound"))v.paused=false;
        else if(is("isSoundLoaded"))return !v.clip->failed;
        else if(is("isMediaPlaying")||is("isMusicPlaying"))return v.playing && !v.paused;
        else if(is("getSoundDuration")||is("getMusicDuration"))return v.clip->duration;
        return 0;
    }
};
}
extern "C" void* rd_audio_new(){try{return new Mixer;}catch(...){return nullptr;}}
extern "C" void rd_audio_drop(Mixer* m){delete m;}
extern "C" void rd_audio_suspend(Mixer* m,int paused){
    if(!m)return;
    {
        std::lock_guard<std::mutex> lock(m->mutex);
        if(m->suspended==bool(paused))return;
        m->suspended=bool(paused);
    }
#ifdef __ANDROID__
    // Same owner as open/destruction. Never hold the callback lock across close.
    if(paused)m->closeOutput();
    else m->open();
#endif
}
extern "C" int rd_audio_cmd(Mixer* m,const char* op,int id,int arg,float gain,const unsigned char* data,int len){
    try{return m?m->command(op,id,arg,std::clamp(gain,0.f,1.f),data,len):0;}catch(...){return 0;}
}
extern "C" void rd_audio_tick(Mixer* m,unsigned frames){
    if(!m)return;
#ifdef __ANDROID__
    if(m->device.load()==1)return;
#endif
    // Offline desktop sink, also advance guest audio timing on output device failure.
    std::lock_guard<std::mutex> lock(m->mutex);
    while(frames){
        float out[1024]{};
        int n=std::min(512u,frames);m->mix(out,n);frames-=n;
    }
}
extern "C" void rd_audio_stats(Mixer* m,char* dst,int len){
    if(!m){snprintf(dst,len,"audio=off");return;}
    std::lock_guard<std::mutex> lock(m->mutex);
    snprintf(dst,len,"audio=%d decoded=%u plays=%u pcm=%llu missing=%u errors=%u",m->device.load(),
        m->decoded,m->played,(unsigned long long)m->nonzero,m->miss,m->errors);
}
