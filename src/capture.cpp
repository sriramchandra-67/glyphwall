#include <glyphfall/app.hpp>
#include <glyphfall/media.hpp>
#include <glyphfall/scene.hpp>
#include <glyphfall/offscreen.hpp>
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
namespace gf {
namespace {
#ifdef _WIN32
constexpr auto backend = "WGL";
size_t peakKiB() {
    PROCESS_MEMORY_COUNTERS counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters))
        throw std::runtime_error("Cannot read process memory");
    return counters.PeakWorkingSetSize / 1024;
}
double cpuSeconds() {
    FILETIME start, end, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &start, &end, &kernel, &user))
        throw std::runtime_error("Cannot read process time");
    auto ticks = [](FILETIME f) { return (uint64_t(f.dwHighDateTime) << 32) + f.dwLowDateTime; };
    return (ticks(kernel) + ticks(user)) / 1e7;
}
#else
constexpr auto backend = "surfaceless EGL";
size_t peakKiB() {
    rusage ru{};
    getrusage(RUSAGE_SELF, &ru);
    return ru.ru_maxrss;
}
double cpuSeconds() { return double(std::clock()) / CLOCKS_PER_SEC; }
#endif
void saveGrids(const Scene& scene, const Path& path) {
    std::ofstream file(path, std::ios::binary);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT);
    for (const auto& grid : {scene.old, scene.first, scene.last}) {
        const int32_t dimensions[] = {grid.cols, grid.rows};
        file.write(reinterpret_cast<const char*>(dimensions), sizeof dimensions);
        if (!grid.cells)
            continue;
        std::vector<float> values(size_t(grid.cols) * grid.rows * 4);
        glBindTexture(GL_TEXTURE_2D, grid.cells);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_FLOAT, values.data());
        checkGL("grid readback");
        file.write(reinterpret_cast<const char*>(values.data()), values.size() * sizeof(float));
    }
    file.close();
}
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
    Path dir = pathFromUtf8(o.get("dir"));
    std::filesystem::create_directories(dir);
    std::ofstream csv(dir / "frames.csv");
    csv.exceptions(std::ios::failbit | std::ios::badbit);
    csv << "index,seconds,phase,a,b,mix,pts,decode_ms,render_ms\n" << std::setprecision(10);
    Offscreen egl;
    Motion motion(root);
    Scene scene(root, motion, size);
    if (o.has("from")) {
        Decoder previous(pathFromUtf8(o.get("from")));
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
    Decoder incoming(pathFromUtf8(o.get("to")));
    auto first = incoming.at(0);
    scene.handoff(scene.prepare(first, s), s);
    glFinish();
    std::vector<double> costs, decodes;
    int missed = 0;
    auto start = Clock::now();
    auto cpu = cpuSeconds();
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
            if (std::getenv("GLYPHFALL_DUMP_GRIDS"))
                saveGrids(scene, (dir / name.str()).replace_extension(".grid"));
        }
    }
    const double wall = ms(start, Clock::now());
    std::sort(costs.begin(), costs.end());
    std::sort(decodes.begin(), decodes.end());
    auto q = [](const auto& a, double pct) { return a[std::ceil(a.size() * pct) - 1]; };
    Json result = {{"backend", backend},
                   {"gpu", (const char*)glGetString(GL_RENDERER)},
                   {"gl", (const char*)glGetString(GL_VERSION)},
                   {"samples", times.size()},
                   {"cpu_percent", 100000. * (cpuSeconds() - cpu) / wall},
                   {"wall_ms", wall},
                   {"max_rss_kib", peakKiB()},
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
