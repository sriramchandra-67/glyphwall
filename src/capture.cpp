#include <glyphfall/app.hpp>
#include <glyphfall/media.hpp>
#include <glyphfall/scene.hpp>
#include <epoxy/egl.h>
#include <sys/resource.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
namespace gf {
namespace {
struct Offscreen {
    EGLDisplay display;
    EGLContext context;
    Offscreen() {
        display = eglGetPlatformDisplayEXT(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
        if (!eglInitialize(display, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_API))
            throw std::runtime_error(
                "Surfaceless EGL initialization failed. Check libglvnd and your GPU driver.");
        EGLint cfg[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
                        EGL_NONE};
        EGLConfig c{};
        EGLint n = 0;
        if (!eglChooseConfig(display, cfg, &c, 1, &n) || !n)
            throw std::runtime_error("No EGL OpenGL configuration");
        EGLint attrs[] = {EGL_CONTEXT_MAJOR_VERSION,
                          4,
                          EGL_CONTEXT_MINOR_VERSION,
                          3,
                          EGL_CONTEXT_OPENGL_PROFILE_MASK,
                          EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
                          EGL_NONE};
        context = eglCreateContext(display, c, EGL_NO_CONTEXT, attrs);
        if (!eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context) || !context)
            throw std::runtime_error("Surfaceless OpenGL 4.3 required");
        glDisable(GL_DITHER);
    }
    ~Offscreen() {
        eglMakeCurrent(display, 0, 0, EGL_NO_CONTEXT);
        eglDestroyContext(display, context);
        eglTerminate(display);
    }
};
using Clock = std::chrono::steady_clock;
double ms(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}
} // namespace
int capture(const Options& o, const Path& root) {
    if (!o.has("to") || !o.has("dir") || !o.paths.empty())
        throw std::runtime_error("capture requires --to FILE --dir DIRECTORY");
    auto wh = o.get("size", "1920x1080");
    auto x = wh.find('x');
    if (x == std::string::npos)
        throw std::runtime_error("Expected --size WIDTHxHEIGHT");
    Size size{integer(wh.substr(0, x), 64, 8192), integer(wh.substr(x + 1), 64, 8192)};
    if (size.w > 4 * size.h || size.h > 4 * size.w)
        throw std::runtime_error("Unsupported aspect ratio");
    auto s = parseSettings(o.values);
    std::vector<double> times;
    if (o.has("times")) {
        std::istringstream input(o.get("times"));
        std::string item;
        while (std::getline(input, item, ','))
            times.push_back(number(item, 0, 86400));
        if (times.empty() || !std::is_sorted(times.begin(), times.end()))
            throw std::runtime_error("Use sorted comma-separated --times in seconds");
    } else {
        double end = number(o.get("seconds", "5.7"), 0, 3600);
        for (int i = 0; i <= int(end * s.fps + 1e-6); ++i)
            times.push_back(double(i) / s.fps);
    }
    Path dir = o.get("dir");
    std::filesystem::create_directories(dir);
    std::ofstream csv(dir / "frames.csv");
    csv.exceptions(std::ios::failbit | std::ios::badbit);
    csv << "index,seconds,phase,a,b,mix,pts,decode_ms,render_ms\n" << std::setprecision(10);
    Offscreen egl;
    Motion motion(root);
    Scene scene(root, motion, size);
    if (o.has("from")) {
        Decoder previous(o.get("from"));
        auto frame = previous.at(number(o.get("old-time", "0"), 0, 86400));
        auto old = s;
        old.effect = Effect::None;
        if (o.has("old-cols"))
            old.cols = integer(o.get("old-cols"), 8, 1024);
        if (o.has("old-mono"))
            old.mono = true;
        scene.handoff(scene.prepare(frame, old), old);
        scene.draw(frame, 0);
    }
    Decoder incoming(o.get("to"));
    auto first = incoming.at(0);
    scene.handoff(scene.prepare(first, s), s);
    glFinish();
    std::vector<double> costs, decodes;
    int missed = 0;
    auto start = Clock::now();
    auto cpu = std::clock();
    for (size_t i = 0; i < times.size(); ++i) {
        auto t0 = Clock::now();
        auto frame = incoming.at(times[i]);
        auto t1 = Clock::now();
        scene.draw(frame, times[i]);
        glFinish();
        auto t2 = Clock::now();
        auto st = scene.state;
        decodes.push_back(ms(t0, t1));
        costs.push_back(ms(t1, t2));
        if (ms(t0, t2) > 1000. / s.fps)
            ++missed;
        csv << i << ',' << times[i] << ',' << st.phase << ',' << st.a << ',' << st.b << ',' << st.mix
            << ',' << frame->pts << ',' << decodes.back() << ',' << costs.back() << '\n';
        if (!o.has("bench")) {
            std::ostringstream name;
            name << std::setfill('0') << std::setw(6) << i << ".png";
            scene.front->save(dir / name.str());
        }
    }
    const double wall = ms(start, Clock::now());
    rusage ru{};
    getrusage(RUSAGE_SELF, &ru);
    std::sort(costs.begin(), costs.end());
    std::sort(decodes.begin(), decodes.end());
    auto q = [](const auto& a, double pct) { return a[std::ceil(a.size() * pct) - 1]; };
    Json result = {{"backend", "surfaceless EGL"},
                   {"gpu", (const char*)glGetString(GL_RENDERER)},
                   {"gl", (const char*)glGetString(GL_VERSION)},
                   {"samples", times.size()},
                   {"cpu_percent", 100000. * (std::clock() - cpu) / CLOCKS_PER_SEC / wall},
                   {"wall_ms", wall},
                   {"max_rss_kib", ru.ru_maxrss},
                   {"over_budget", missed},
                   {"render_p50_ms", q(costs, .5)},
                   {"render_p95_ms", q(costs, .95)},
                   {"decode_p50_ms", q(decodes, .5)},
                   {"decode_p95_ms", q(decodes, .95)},
                   {"png", !o.has("bench")}};
    std::ofstream(dir / "metrics.json") << result.dump(2) << '\n';
    std::cout << result.dump() << '\n';
    return 0;
}
} // namespace gf
