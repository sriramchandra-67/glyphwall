#include <glyphfall/control.hpp>
#include <glyphfall/media.hpp>
#include <glyphfall/platform.hpp>
#include <glyphfall/scene.hpp>
#include <algorithm>
#include <cmath>
#include <csignal>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <chrono>
#include <unistd.h>
namespace gf {
namespace {
using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;
namespace fs = std::filesystem;
volatile std::sig_atomic_t quit = 0;
void stop(int) {
    quit = 1;
}
double seconds(Time from, Time to) {
    return std::chrono::duration<double>(to - from).count();
}
Time after(Time t, double delta) {
    return t + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(delta));
}
struct Playback {
    Path path;
    Settings settings;
    std::shared_ptr<Stream> stream;
    Time origin;
    uint64_t id;
};
struct Screen {
    std::unique_ptr<Scene> scene;
    std::shared_ptr<Playback> source;
    Time due{}, shown{};
    uint64_t frames = 0, late = 0;
    double fps = 0, presentMs = 0;
    bool dirty = false;
    Picture picture;
};
struct Playlist {
    Path directory;
    std::vector<Path> files;
    size_t index = 0;
    void open(Path dir) {
        if (!fs::is_directory(dir))
            throw std::runtime_error("Expected wallpaper directory: " + dir.string());
        directory = fs::canonical(dir);
        files.clear();
        const std::set<std::string> supported = {".png", ".jpg", ".jpeg", ".webp",
                                                 ".mp4", ".mkv", ".webm"};
        for (auto& entry : fs::directory_iterator(directory)) {
            auto ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(),
                           [](unsigned char c) { return std::tolower(c); });
            if (supported.contains(ext) && entry.is_regular_file())
                files.push_back(entry.path());
        }
        if (files.empty())
            throw std::runtime_error("No supported files in " + directory.string());
        std::sort(files.begin(), files.end());
        index = 0;
    }
    void restore() {
        std::ifstream state(xdgPath(true));
        if (!state)
            return;
        Json data;
        state >> data;
        open(data.at("directory").get<std::string>());
        auto i = std::find(files.begin(), files.end(), Path(data.at("selected").get<std::string>()));
        if (i != files.end())
            index = i - files.begin();
    }
    void save() const {
        auto f = xdgPath(true);
        fs::create_directories(f.parent_path());
        auto temp = f.string() + "." + std::to_string(getpid());
        std::ofstream out(temp);
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out << Json{{"directory", directory.string()}, {"selected", files.at(index).string()}}.dump()
            << '\n';
        out.close();
        fs::rename(temp, f);
    }
};
struct Request {
    std::shared_ptr<Playback> next;
    std::string output;
    Client reply;
    std::unique_ptr<Playlist> playlist;
};
class Engine {
    std::ofstream trace;
    Path root;
    Settings defaults;
    Desktop& display;
    Motion motion;
    std::map<std::string, Screen> screens;
    std::shared_ptr<Playback> common;
    std::unique_ptr<Request> pending;
    std::string lastError;
    Playlist playlist;
    uint64_t request = 0;
    bool paused = false;
    Time frozen{};
    Time now() const { return paused ? frozen : Clock::now(); }
    void pause(bool on) {
        if (on == paused)
            return;
        if (on)
            frozen = Clock::now();
        else {
            auto delta = Clock::now() - frozen;
            std::set<Playback*> changed;
            if (common)
                changed.insert(common.get());
            for (auto& [_, s] : screens)
                if (s.source) {
                    changed.insert(s.source.get());
                    s.due += delta;
                    s.shown += delta;
                }
            for (auto* p : changed)
                p->origin += delta;
        }
        paused = on;
    }
    Json status() {
        Json states = Json::array();
        for (auto& [name, s] : screens) {
            auto& stage = s.scene->state;
            Json item = {
                {"output", name},
                {"size", {s.scene->size.w, s.scene->size.h}},
                {"source", s.source ? s.source->path.string() : ""},
                {"phase", s.source ? stage.phase : "empty"},
                {"width",
                 int(std::round(std::pow(stage.a, 1. - stage.mix) * std::pow(stage.b, stage.mix)))},
                {"fps",
                 !s.source || paused || (s.source->stream->still() && stage.t >= 2.8) ? 0 : s.fps},
                {"frames", s.frames},
                {"missed_intervals", s.late},
                {"present_ms", s.presentMs},
                {"pts", s.picture ? s.picture->pts : 0},
                {"id", s.source ? s.source->id : 0}};
            states.push_back(item);
        }
        return {{"outputs", states},
                {"backend", display.backend()},
                {"gpu", (const char*)glGetString(GL_RENDERER)},
                {"paused", paused},
                {"pending", pending ? pending->next->path.string() : ""},
                {"request_id", request},
                {"last_error", lastError},
                {"playlist", playlist.directory.string()}};
    }
    void savePlaylist(std::unique_ptr<Playlist> next) {
        if (!next)
            return;
        playlist = std::move(*next);
        try {
            playlist.save();
        } catch (const std::exception& e) {
            lastError = "Playlist state: " + std::string(e.what());
        }
    }
    void cancel(const std::string& reason) {
        if (!pending)
            return;
        pending->reply->reply({{"error", reason}, {"id", pending->next->id}});
        pending.reset();
    }
    void select(Client peer, const Options& o) {
        ++request;
        auto output = o.get("output");
        if (!output.empty() && !screens.contains(output))
            throw std::runtime_error("Unknown output '" + output + "'. See glyphfall status");
        if (screens.empty())
            throw std::runtime_error("No configured outputs");
        std::unique_ptr<Playlist> chosen;
        Path file;
        if (o.command == "set")
            file = o.paths[0];
        else {
            chosen =
                std::make_unique<Playlist>(pending && pending->playlist ? *pending->playlist : playlist);
            if (o.command == "playlist")
                chosen->open(o.paths[0]);
            else {
                size_t n = chosen->files.size();
                if (!n)
                    throw std::runtime_error("Use glyphfall playlist DIRECTORY first");
                chosen->index = (chosen->index + (o.command == "next" ? 1 : n - 1)) % n;
            }
            file = chosen->files[chosen->index];
        }
        if (!file.is_absolute() || !fs::is_regular_file(file))
            throw std::runtime_error("No regular local file: " + file.string());
        file = fs::canonical(file);
        auto settings = parseSettings(o.values, defaults);
        bool same = !o.has("replay");
        for (auto& [name, s] : screens)
            if (output.empty() || name == output) {
                if (!s.source || s.source->path != file || s.source->settings != settings)
                    same = false;
            }
        cancel("Superseded by a newer selection");
        lastError.clear();
        if (same) {
            if (output.empty())
                common = screens.begin()->second.source;
            savePlaylist(std::move(chosen));
            peer->reply({{"ok", true}, {"id", request}});
            return;
        }
        auto playback =
            std::make_shared<Playback>(file, settings, std::make_shared<Stream>(file), Time{}, request);
        pending = std::make_unique<Request>(playback, output, peer, std::move(chosen));
    }
    void prepare() {
        if (!pending)
            return;
        auto& r = *pending;
        auto next = r.next;
        auto error = next->stream->error();
        if (!error.empty())
            throw std::runtime_error(error);
        auto frame = next->stream->at(0);
        if (!frame)
            return;
        std::map<std::string, std::unique_ptr<Renderer>> prepared;
        for (auto& [name, s] : screens)
            if (r.output.empty() || r.output == name)
                prepared[name] = s.scene->prepare(frame, next->settings);
        if (prepared.empty())
            throw std::runtime_error("Selected output disappeared");
        next->origin = now();
        for (auto& [name, renderer] : prepared) {
            auto& s = screens.at(name);
            s.scene->handoff(std::move(renderer), next->settings);
            s.source = next;
            s.dirty = true;
            s.due = next->origin;
            s.picture = frame;
        }
        if (r.output.empty())
            common = next;
        lastError.clear();
        savePlaylist(std::move(r.playlist));
        r.reply->reply({{"ok", true}, {"id", next->id}});
        pending.reset();
    }
    void updateOutputs(const std::vector<Output>& outputs) {
        std::erase_if(screens, [&](auto& item) {
            return std::none_of(outputs.begin(), outputs.end(),
                                [&](auto& o) { return o.name == item.first; });
        });
        for (auto& o : outputs) {
            auto& s = screens[o.name];
            if (s.scene && s.scene->size == o.size)
                continue;
            if (!s.scene)
                s.source = common;
            s.scene = std::make_unique<Scene>(root, motion, o.size);
            if (s.source) {
                auto p = s.source;
                auto frame = p->stream->at(seconds(p->origin, now()));
                auto direct = p->settings;
                direct.effect = Effect::None;
                s.scene->handoff(s.scene->prepare(frame, direct), direct);
                s.dirty = true;
                s.due = now();
                s.picture = frame;
            }
        }
    }

  public:
    Engine(const Path& root, Settings s, Desktop& display)
        : root(root), defaults(s), display(display), motion(root) {
        if (auto file = std::getenv("GLYPHFALL_TRACE")) {
            trace.open(file);
            if (!trace)
                throw std::runtime_error("Cannot open GLYPHFALL_TRACE");
            trace << "output,id,seconds,phase,pts,interval_ms,submit_ms,swap_ms,missed\n"
                  << std::setprecision(10);
        }
        try {
            playlist.restore();
        } catch (const std::exception& e) {
            lastError = e.what();
        }
    }
    void command(Client peer, const Options& o) {
        try {
            if (o.command == "status") {
                peer->reply(status());
                return;
            }
            if (o.command == "stop")
                quit = 1;
            else if (o.command == "pause")
                pause(true);
            else if (o.command == "resume")
                pause(false);
            else if (o.command == "toggle")
                pause(!paused);
            else {
                select(peer, o);
                return;
            }
            peer->reply({{"ok", true}});
        } catch (const std::exception& e) {
            lastError = e.what();
            peer->reply({{"error", lastError}});
        }
    }
    int tick() {
        auto outputs = display.outputs();
        updateOutputs(outputs);
        try {
            prepare();
        } catch (const std::exception& e) {
            lastError = e.what();
            cancel(lastError);
        }
        int delay = pending ? 4 : 1000;
        auto stamp = now();
        for (auto& o : outputs) {
            auto& s = screens.at(o.name);
            if (!s.source || !o.ready)
                continue;
            auto& play = *s.source;
            auto& scene = *s.scene;
            auto& stream = *play.stream;
            bool done = scene.state.t >= 2.8;
            if (!s.dirty && (paused || (done && stream.still())))
                continue;
            if (s.due <= stamp || s.dirty) {
                auto elapsed = (s.dirty && scene.settings.effect != Effect::None &&
                                seconds(play.origin, stamp) < .002)
                                   ? 0.
                                   : std::max(0., seconds(play.origin, stamp));
                auto frame = stream.at(elapsed);
                if (auto error = stream.error(); !error.empty()) {
                    lastError = error;
                    continue;
                }
                bool update = s.dirty || !done || frame != s.picture;
                double hz = play.settings.fps;
                if (done && !s.dirty && stream.fps() > 0)
                    hz = std::min(hz, stream.fps());
                double period = 1. / hz;
                if (update) {
                    auto dispatch = Clock::now();
                    display.begin(o.name);
                    scene.draw(frame, elapsed);
                    scene.front->present();
                    auto start = Clock::now();
                    display.present(o.name);
                    s.presentMs = seconds(start, Clock::now()) * 1000;
                    if (!s.dirty && stamp > s.shown) {
                        double rate = 1. / seconds(s.shown, stamp);
                        s.fps = s.fps > 0 ? .85 * s.fps + .15 * rate : rate;
                    }
                    if (trace.is_open()) {
                        trace << std::quoted(o.name) << ',' << play.id << ',' << elapsed << ','
                              << scene.state.phase << ',' << frame->pts << ','
                              << (s.dirty ? 0 : 1000 * seconds(s.shown, stamp)) << ','
                              << 1000 * seconds(dispatch, start) << ',' << s.presentMs << ','
                              << (s.dirty ? 0 : std::max(0, int(seconds(s.due, stamp) / period)))
                              << '\n';
                    }
                    s.shown = stamp;
                    s.frames++;
                    s.picture = frame;
                }
                if (s.dirty)
                    s.due = stamp;
                int skipped = std::max(0, int(seconds(s.due, stamp) / period));
                s.late += skipped;
                s.due = after(s.due, (1 + skipped) * period);
                s.dirty = false;
            }
            if (!paused && !(scene.state.t >= 2.8 && stream.still()))
                delay = std::min(delay, std::max(0, int(std::ceil(seconds(now(), s.due) * 1000))));
        }
        return delay;
    }
};
} // namespace
int daemon(const Options& o, const Path& root) {
    Settings defaults;
    auto file = xdgPath(false);
    if (fs::exists(file)) {
        std::ifstream in(file);
        Json config;
        in >> config;
        if (!config.is_object())
            throw std::runtime_error("Expected a JSON object in " + file.string());
        for (auto& [k, _] : config.items()) {
            static const std::set<std::string> keys = {
                "transition", "direction", "duration-ms", "start-cols", "cols",
                "fps",        "seed",      "fit",         "mono",       "spaces"};
            if (!keys.contains(k))
                throw std::runtime_error("Unknown config key " + k);
        }
        defaults = parseSettings(config);
    }
    defaults = parseSettings(o.values, defaults);
    Socket socket;
    Desktop desktop(o.get("backend", "auto"));
    Engine engine(root, defaults, desktop);
    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);
    std::cerr << "glyphfall: " << desktop.backend() << " / " << glGetString(GL_RENDERER) << "\n";
    while (!quit) {
        int timeout = engine.tick();
        desktop.dispatch(socket.fd, timeout);
        socket.acceptOne([&](Client peer, Options opt) { engine.command(peer, opt); });
    }
    return 0;
}
} // namespace gf
