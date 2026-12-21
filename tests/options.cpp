#include <glyphfall/app.hpp>
#include <cassert>
#include <stdexcept>
int main() {
    assert(gf::Options({"rotation", "--interval-minutes", "0"}).get("interval-minutes") == "0");
    assert(gf::Options({"set", "p", "--interval-minutes", "7"}).get("interval-minutes") == "7");
    gf::Settings base;
    base.spaces = true;
    base.cols = 123;
    auto parse = [&](gf::Args args) { return gf::parseSettings(gf::Options(args).values, base); };
    assert(parse({"set", "path"}) == base);
    auto s = parse({"set", "path", "--cols", "auto", "--no-spaces"});
    assert(!s.spaces && s.cols == 0);
    assert(gf::stage(5, s, {1920, 1080}).a == 200);
    assert(gf::stage(5, s, {960, 600}).a == 160);
    auto small = parse({"adjust", "--cols", "auto", "--max-cols", "50"});
    assert(gf::stage(5, small, {1920, 1080}).a == 50);
    assert(gf::parseConfig(gf::serializeSettings(small)) == small);
    s.maxCols = 640;
    assert(gf::stage(5, s, {1920, 1080}).a == 320);
    assert(gf::stage(5, s, {2560, 1600}).a == 427);
    assert(gf::parseConfig(gf::serializeSettings(base)) == base);
    assert(!gf::serializeSettings(s).contains("cols"));
    for (gf::Args invalid : std::vector<gf::Args>{{"set", "p", "--cols", "0"},
                                                  {"adjust", "--max-cols", "7"},
                                                  {"adjust", "--max-cols", "1025"},
                                                  {"adjust", "path"},
                                                  {"rotation"},
                                                  {"rotation", "--interval-minutes", "-1"},
                                                  {"playlist", "p", "--interval-minutes", "1.5"},
                                                  {"set", "p", "--no-spaces", "--spaces"}}) {
        try {
            parse(invalid);
            assert(false);
        } catch (const std::invalid_argument&) {
        }
    }
}
