#include <glyphfall/media.hpp>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#undef near
#endif

using namespace gf;
using namespace std::chrono_literals;
namespace fs=std::filesystem;

static bool near(double a,double b){return std::abs(a-b)<1e-6;}

template<class F>
void waitFor(F ready){
    const auto deadline=std::chrono::steady_clock::now()+10s;
    while(!ready()){
        assert(std::chrono::steady_clock::now()<deadline);
        std::this_thread::sleep_for(1ms);
    }
}

static void movie(const Path& path){
    Decoder d(path);
    assert(!d.still()&&near(d.fps(),30));
    Picture first=d.at(0),half=d.at(.5);
    assert(near(first->pts,0)&&near(half->pts,.5));
    assert(half==d.at(.505)&&first->rgba!=half->rgba);
    for(double boundary:{3.,6.}){
        Picture last=d.at(boundary-.001);
        assert(std::abs(last->pts-89./30)<.001);
        assert(near(last->pts+last->duration,3.));
        Picture again=d.at(boundary);
        assert(near(again->pts,0)&&first->rgba==again->rgba);
    }
    assert(d.at(864.5)->rgba==half->rgba);

    Stream video(path);
    waitFor([&]{assert(video.error().empty());return bool(video.at(0));});
    auto start=video.at(0);
    std::this_thread::sleep_for(50ms);
    assert(!video.still()&&near(video.fps(),30));
    assert(start==video.at(0)&&start->rgba==first->rgba);
    // Simulate a stalled renderer. Polling may hold a previous frame but
    // should eventually catch up without the caller draining all 195 frames.
    waitFor([&]{
        assert(video.error().empty());
        auto frame=video.at(6.5);
        assert(frame);
        return near(frame->pts,.5)&&frame->rgba==half->rgba;
    });
    assert(start->rgba==first->rgba);
}

static void timing(){
    Decoder original("variable frames.mp4"),rotated("rotated.mp4");
    auto a=original.at(0),b=rotated.at(0);
    assert(a->w==70&&a->h==50&&near(a->sar,2));
    assert(b->w==50&&b->h==70&&near(b->sar,.5));
    for(int y=0;y<a->h;++y)for(int x=0;x<a->w;++x){
        auto pixel=a->rgba.data()+4*(x+y*a->w);
        auto dest=b->rgba.data()+4*(y+(a->w-1-x)*b->w);
        assert(std::equal(pixel,pixel+4,dest));
    }
    assert(near(a->pts,0));
    auto held=original.at(.2);
    assert(near(held->duration,.3)&&held==original.at(.499));
    assert(near(original.at(.5)->pts,.5));
    assert(original.at(1.2)->rgba==a->rgba);
    assert(original.at(2.4)->rgba==a->rgba);
}

static void colors(){
    for(auto name:{"pc.mp4","tv.mp4"}){
        auto frame=Decoder(name).at(0);
        std::ifstream reference(std::string(name)+".rgba",std::ios::binary);
        std::vector<uint8_t> rgba(frame->rgba.size());
        reference.read(reinterpret_cast<char*>(rgba.data()),rgba.size());
        assert(reference);
        for(size_t i=0;i<rgba.size();++i)
            assert(std::abs(int(rgba[i])-int(frame->rgba[i]))<=3);
    }
    for(auto name:{"alpha.png","alpha.webp","flat.jpg","exif.jpg"}){
        Decoder d(name);
        auto f=d.at(0);
        assert(d.still()&&d.fps()==0&&d.at(200)==f);
        assert(f->w==(Path(name)=="exif.jpg"?51:71));
        assert(f->rgba.size()==71*51*4);
        for(size_t i=0;i<f->rgba.size();i+=4){
            assert(std::abs(f->rgba[i]-199)<=3);
            assert(f->rgba[i+3]==(Path(name).extension()==".jpg"?255:80));
        }
    }
}
static auto descriptors(){
#ifdef _WIN32
    DWORD count = 0;
    assert(GetProcessHandleCount(GetCurrentProcess(), &count));
    return count;
#else
    return std::distance(fs::directory_iterator("/proc/self/fd"),fs::directory_iterator());
#endif
}
static void cancel(const Path& fixtures){
    auto before=descriptors();
    for(int i=0;i<24;++i){
        Stream discarded(fixtures/(i%2?"motion.mp4":"motion.webm"));
        if(i%3)std::this_thread::sleep_for(2ms);
    }
    for(auto bad:{"broken.png","missing","playlist.m3u8","/dev/null",".","audio.mp4","https://invalid/clip"}){
        Stream rejected(bad);
        waitFor([&]{return !rejected.error().empty();});
        assert(!rejected.at(0));
    }
    {
        Stream recovered(fixtures/"landscape.png");
        waitFor([&]{return bool(recovered.at(0));});
        assert(recovered.still()&&recovered.at(0)==recovered.at(20));
    }
    assert(before==descriptors());
}
int main(int argc,char** argv){
    assert(argc==2);
    Path fixtures(argv[1]);
    for(auto name:{"motion.mp4","motion.mkv","motion.webm"})movie(fixtures/name);
    timing();
    colors();
    cancel(fixtures);
    std::cout<<"Media checks passed\n";
}
