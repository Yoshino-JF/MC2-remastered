#include "texture_worker.h"
#include "color_lut.h"
#include <cassert>
#include <fstream>
using namespace texture_cache;

int main(int argc,char** argv){
    assert(argc==2);
    fs::path root=argv[1];
    assert(fs::is_empty(root));
    // Non-square, deliberately padded RGB. Equivalent RGBA must share a key.
    constexpr unsigned w=128,h=256,row=w*3+8;
    Bytes rgb(row*h,0),rgba(w*h*4,255);
    for(unsigned i=0;i<w*h;i++)for(unsigned c=0;c<3;c++)
        rgb[i/w*row+3*(i%w)+c]=rgba[4*i+c]=uint8_t(i%w+c);
    Source a,b,rejected;
    assert(a.copy(rgb.data(),w,h,row,3)&&b.copy(rgba.data(),w,h,w*4,4)&&a.rgba==b.rgba);
    assert(!rejected.copy(nullptr,w,h,row,3)&&!rejected.copy(rgb.data(),w,h,row-10,3));
    assert(!rejected.copy(rgb.data(),w,64,row,3)&&!rejected.copy(rgb.data(),1025,h,row,3));
    rgba.back()=254;
    assert(!rejected.copy(rgba.data(),w,h,w*4,4));
    std::fill(rgba.begin(),rgba.end(),255);
    assert(!rejected.copy(rgba.data(),w,h,w*4,4));
    for(unsigned i=0;i<w*h;++i){rgba[4*i]=128+i%4;rgba[4*i+1]=128;}
    assert(!rejected.copy(rgba.data(),w,h,w*4,4));
    Cache cold(root);
    auto original=cold.get(a,false,false);
    assert(original.size()==w*h*16 && cold.built==1 && cold.writes==1);
    auto file=fs::directory_iterator(root)->path();
    Cache warm(root);
    assert(warm.get(b,false,false)==original && warm.hits==1 && !warm.built);
    // Corruption with unchanged length, swapped header, truncated and trailing bytes.
    for(unsigned i=0;i<4;++i){
        if(i==0 || i==1){
            std::fstream f(file,std::ios::in|std::ios::out|std::ios::binary);
            auto pos=i==0?sizeof(Cache::Header)+7:0;
            f.seekg(pos);int old=f.get();assert(old!=EOF);
            f.seekp(pos);f.put(char(old^1));
        }else if(i==2)fs::resize_file(file,16);
        else std::ofstream(file,std::ios::app|std::ios::binary).put('x');
        assert(warm.get(a,false,false)==original && warm.bad==i+1 && warm.writes==i+1);
    }
    assert(warm.get(a,true,false)!=original && warm.built==5);
    a.rgba[0]^=127;
    assert(warm.get(a,false,false)!=original && warm.built==6);
    Cache full(root);
    full.limit=1;
    assert(full.get(b,false,true)==original && full.skipped==1 && !full.writes);
    Cache absent(root/"absent");
    assert(absent.get(b,false,false)==original && absent.skipped==1);
    std::puts("PASS rectangle, row padding, alpha/normal/flat rejection, reuse, invalidation, corruption x4, quota and missing directory");
    Worker worker(argv[1]);
    auto stale=worker.submit(Source(a),false,true);
    stale.reset(); // Simulate deletion and GL name reuse before the upload.
    auto fresh=worker.submit(Source(b),false,false);
    auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while(!fresh->ready.load(std::memory_order_acquire)){
        assert(std::chrono::steady_clock::now()<until);
        std::this_thread::yield();
    }
    assert(fresh->pixels==original);
    worker.stop();
    assert(worker.submitted==2&&worker.completed>=1&&worker.failed==0&&worker.cache.hits>=1);
    {
        Worker shutdown(argv[1]);
        std::vector<std::shared_ptr<Worker::Job>> batch;
        for(int i=0;i<12;++i)batch.push_back(shutdown.submit(Source(a),i&1,i&2));
        shutdown.stop();
        assert(shutdown.completed<=12&&shutdown.failed==0);
    }
    auto cube=color_lut::mildContrast();
    auto lut=color_lut::strips(cube);
    for(int r=0;r<16;r++)for(int g=0;g<16;g++)for(int z=0;z<16;z++){
        int k=4*(r+16*z+256*g);
        for(int c=0;c<4;++c)assert(lut[k+c]==cube[4*(r+16*g+256*z)+c]);
        k+=cube.size();
        assert(lut[k]==r*17&&lut[k+1]==g*17&&lut[k+2]==z*17&&lut[k+3]==255);
    }
    std::puts("PASS background ownership, stale result, stop with queued work, 4096 LUT entries and identity");
}
