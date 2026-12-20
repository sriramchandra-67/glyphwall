#include <glyphfall/platform.hpp>
#include <epoxy/gl.h>
#include <cassert>
#include <chrono>
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    gf::Desktop host(argv[1]);
    std::cout << host.backend() << " " << glGetString(GL_RENDERER) << std::endl;
    using Clock = std::chrono::steady_clock;
    auto start = Clock::now();
    int frames = 0, polls = 0;
    while (Clock::now() - start < std::chrono::seconds(3)) {
        for (auto& o : host.outputs()) {
            if (!o.ready || frames >= 30) continue;
            if (!frames) std::cout << o.name << " " << o.size.w << "x" << o.size.h << std::endl;
            host.begin(o.name);
            glViewport(0, 0, o.size.w, o.size.h);
            glClearColor(.3, .5, .7, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            assert(glGetError() == GL_NO_ERROR);
            host.present(o.name);
            ++frames;
        }
        host.dispatch(-1, frames >= 30 ? 250 : 10);
        ++polls;
    }
    std::cout << frames << " frames, " << polls << " polls" << std::endl;
    assert(frames == 30);
}
