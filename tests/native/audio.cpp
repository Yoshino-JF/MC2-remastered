// Offline mixer test. Only use the verified local sample produced by pack.py.
#include "../../native/preview/audio.cpp"
#include <cassert>
#include <fstream>
#include <sstream>
#include <string>
static void rateTest(){
    constexpr double tau=6.283185307179586;
    for(int hz:{22050,44100,48000}){
        int n=hz/5;
        Samples pcm(static_cast<short*>(malloc(2*n*sizeof(short))),free);
        for(int i=0;i<n;i++){
            pcm.get()[2*i]=short(12000*std::sin(tau*9000*i/hz));
            pcm.get()[2*i+1]=short(12000*std::sin(tau*6000*i/hz));
        }
        auto original=pcm.get();
        assert(convert(pcm,n,2,hz) && n==9600);
        if(hz==48000)assert(pcm.get()==original);
        for(int ch=0;ch<2;ch++){
            double rms=0;
            for(int i=480;i<9120;i++){
                double sample=pcm.get()[2*i+ch];
                rms+=sample*sample;
                assert(std::abs(sample-12000*std::sin(tau*(ch?6000:9000)*i/48000))<350);
            }
            assert(std::abs(10*std::log10(rms/(8640.*72000000.)))<.5);
        }
    }
    puts("PASS 6/9 kHz channel isolation, phase, gain, sample count and 48 kHz passthrough");
}
int main(){
    rateTest();
    std::ifstream plan("out/rd-preview/ranges.tsv");
    std::ifstream pack("out/rd-preview/sample.bin",std::ios::binary);
    assert(plan && pack);
    Mixer mixer;
    std::vector<std::vector<unsigned char>> files;
    std::string row;
    int stereo=0;
    while(std::getline(plan,row)){
        std::istringstream fields(row);
        std::string key;
        std::getline(fields,key,'\t');
        if(!key.ends_with(".ogg"))continue;
        int size,first,n,offset;
        fields>>size>>first>>n>>offset;
        assert(fields && size==n && first==0 && n>0);
        auto& b=files.emplace_back(n);
        pack.seekg(offset);
        assert(pack.read((char*)b.data(),n));
        Clip meta(b.data(),n);
        mixer.command("loadSoundPool",1,0,1,b.data(),n);
        auto* c=mixer.voices.at(1).clip;
        assert(c->pcm && c->hz==48000 && c->count>0 && c->duration>0 && abs(c->duration-meta.duration)<=2);
        assert(std::abs(c->count/48.-meta.duration)<=2);
        if(c->channels==2)stereo++;
        if(key.ends_with("mus_oilrig_idle.ogg")){
            auto cmd=[&](const char* op){return mixer.command(op,9,0,1,nullptr,0);};
            mixer.command("loadMusic",9,0,1,b.data(),n);
            assert(cmd("getMusicDuration")==c->duration);
            mixer.command("playMusic",9,1,1,nullptr,0);
            assert(cmd("isMusicPlaying")==1);
            rd_audio_tick(&mixer,48000);
            assert(mixer.nonzero>0);
            auto before=mixer.nonzero;
            const auto cursor=mixer.voices.at(~9).pos;
            rd_audio_suspend(&mixer,1);
            rd_audio_suspend(&mixer,1);
            rd_audio_tick(&mixer,48000);
            assert(mixer.nonzero==before && mixer.voices.at(~9).pos==cursor);
            rd_audio_suspend(&mixer,0);
            assert(cmd("isMusicPlaying")==1);
            cmd("pauseMusic");rd_audio_tick(&mixer,4800);
            rd_audio_suspend(&mixer,1);
            rd_audio_suspend(&mixer,0);
            assert(mixer.nonzero==before && !cmd("isMusicPlaying"));
            cmd("resumeMusic");
            mixer.command("setVolume",-1,0,0,nullptr,0);
            rd_audio_tick(&mixer,4800);
            assert(mixer.nonzero==before && cmd("isMusicPlaying"));
            mixer.command("setVolume",-1,0,1,nullptr,0);
            mixer.voices.at(~9).pos=c->count-1;
            rd_audio_tick(&mixer,48000);
            assert(mixer.nonzero>before && cmd("isMusicPlaying"));
            cmd("stopMusic");assert(!cmd("isMusicPlaying"));
        }
    }
    assert(files.size()==1217 && stereo==61 && mixer.errors==0 && mixer.miss==0);
    assert(mixer.cacheBytes<=64*1024*1024 && mixer.nonzero>0);
    printf("PASS %zu OGG, %d stereo, duration, PCM, loop, pause/resume, volume, stop, eviction\n",files.size(),stereo);
}
