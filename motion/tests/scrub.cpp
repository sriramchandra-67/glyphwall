// Headless scrub of the same timeline and per-column field sent to OpenGL.
// Keep assertions active in Release builds.
#include <glyphfall/core.hpp>
#include "../columns.hpp"
#include <cmath>
#include <cstring>
#include <iostream>
#include <set>
#include <stdexcept>

namespace {
using namespace gf;
void require(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

void timing() {
    Settings s;
    Size size;
    require(s.durationMs == 5000, "default duration");
    require(stage(4.99,s,size).phase == "resolved", "early steady state");
    require(stage(5,s,size).phase == "steady", "default endpoint");
    // The canonical storyboard is 2.8 s before duration scaling.
    s.durationMs = 2800;
    const auto reference = s;
    require(stage(-.1,s,size).t == 0, "negative time");
    require(stage(0,s,size).phase == "fall", "initial effect");
    require(stage(1.25,s,size).phase == "hold", "late coarse stage");
    require(stage(1.55,s,size).a == 80, "coarse hold cut short");
    require(stage(2.7,s,size).phase == "resolved", "late resolve");
    require(stage(2.8,s,size).phase == "steady", "late steady state");
    require(stage(3.5,s,{960,600}).a == 160, "auto width");
    require(stage(3.5,s,size).a == 200, "default cap");
    s.maxCols = 640;
    require(stage(3.5,s,{1536,960}).a == 256, "raised cap");
    require(stage(3.5,s,{7680,4320}).a == 640, "auto width limit");
    s.maxCols = reference.maxCols;
    s.effect = Effect::Wipe;
    s.rtl = true;
    require(stage(.8,s,size).phase == "wipe", "incorrect wipe effect");
    for (int ms : {31, 144, 500, 733, 1400, 2400, 2800, 3300, 5111, 8391}) {
        s.durationMs = ms;
        for (double t : {0.,.20,.55,.85,1.25,1.45,1.55,1.9,2.25,2.7,2.8,3.5}) {
            Stage got = stage(ms/1000.*t/2.8,s,size);
            Stage ref = stage(t,reference,size);
            require(std::abs(got.t-ref.t) < 1.e-12, "duration rescaling");
            require(got.a == ref.a && got.b == ref.b && std::abs(got.mix-ref.mix) < 1.e-6,
                    "wipe and fall levels differ");
            require(t < 1.25 || got.phase == ref.phase, "phase cut drift");
        }
    }
    s.cols = 213;
    s.durationMs = 0;
    require(stage(0,s,size).a == 213 && stage(0,s,size).phase == "steady", "zero duration");
    s.durationMs = 2800;
    s.effect = Effect::None;
    require(stage(0,s,size).a == 213 && stage(0,s,size).phase == "steady", "direct switch");
}

void levels() {
    for (auto [start,end] : {std::pair{80,320}, {8,1024}, {100,101}, {83,265}, {80,80}, {80,32}}) {
        Settings s;
        s.startCols = start;
        s.cols = end;
        std::set<int> seen;
        double previous = 0;
        for (int i = 0; i <= s.durationMs + 100; ++i) {
            Stage st = stage(i*.001,s,{});
            seen.insert(st.a);
            require(st.a <= st.b && st.b <= end && st.mix >= 0 && st.mix <= 1, "invalid pair");
            double effective = std::exp(std::lerp(std::log(st.a),std::log(st.b),st.mix));
            require(effective+1e-6 >= previous, "regressing level");
            double u = std::clamp((st.t-1.55)/1.15,0.,1.);
            double wanted = std::exp(std::lerp(std::log(std::min(start,end)),std::log(end),u*u*(3-2*u)));
            require(std::abs(effective-wanted)<1e-4, "logarithmic interpolation changed");
            if (st.t <= 1.55 || st.t >= 2.7)
                require(st.a == st.b && st.mix == 0, "temporary layer still requested");
            previous = effective;
        }
        if (start == 80 && end == 320)
            require(seen == std::set{80,120,160,240,320}, "missing canonical density");
    }
}

void strands() {
    using namespace gf::motion;
    std::vector<Column> a, b, previous;
    for (int count : {8,80,159,320,511,640,1024}) {
        for (uint32_t seed : {0u,42u,8762u,~0u}) {
            for (int i=0; i<=75; ++i) {
                columns(a,count,seed,i/60.);
                require(int(a.size()) == count, "wrong column count");
                for (int j=0; j<count; ++j) {
                    const auto& v = a[j];
                    require(v.trail >= .037 && v.trail <= .23 && v.lag>0 && v.lag<1,
                            "partition gap or invalid trail");
                    require(v.previous <= v.offset, "time runs backward");
                    if (i == 0) require(v.offset == 0, "not starting at rest");
                    else require(v.offset >= previous[j].offset, "upward travel");
                    if (i == 75) require(v.offset-v.trail >= .999999, "late trails");
                }
                if (i % 2 == 0) {
                    columns(b,count,~seed,1.25-i/60.);
                    columns(b,count,seed,(i/2)/30.);
                    require(!std::memcmp(a.data(),b.data(),count*sizeof(Column)),
                            "seeking or frame cadence affects displacement");
                }
                previous = a;
            }
        }
    }
    columns(a,320,42,.55);
    int narrow=0, wide=0;
    for (int i=0; i<320;) {
        int j=i+1;
        while (j<320 && a[j].offset==a[i].offset) ++j;
        require(j-i <= 9, "overwide ribbon");
        if (j-i >= 4) ++wide; else ++narrow;
        i=j;
    }
    require(narrow>wide && wide>5, "missing strand variation");
    auto [lo,hi] = std::minmax_element(a.begin(),a.end(),
        [](Column x,Column y){return x.offset < y.offset;});
    require(lo->offset < .3 && hi->offset > .6, "insufficient travel spread");
    std::cout << narrow << " narrow groups, " << wide << " wide groups, displacement "
              << lo->offset << " to " << hi->offset << " at 0.55 s\n";
}
}
int main() try {
    timing();
    levels();
    strands();
    std::cout << "Motion scrub passed\n";
} catch (const std::exception& e) {
    std::cerr << "Motion scrub failed: " << e.what() << '\n';
    return 1;
}
