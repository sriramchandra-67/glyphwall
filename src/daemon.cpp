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
#include <optional>
#include <numeric>
#include <random>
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
    Time due{}, shown{}, transitionOrigin{};
    uint64_t frames = 0, late = 0;
    double fps = 0, presentMs = 0;
    bool dirty = false;
    Picture picture;
};
struct Playlist {
    Path directory;
    std::vector<Path> files;
    size_t index = 0;
    int minutes = 0;
    std::string output;
    std::optional<Settings> settings;
    // A single shuffled deck also serves as back/forward history. Keep at
    // most the prior round and the current one, even after days of playback.
    std::vector<size_t> order;
    size_t position = 0;
    void deal(bool initial) {
        static std::mt19937 rng(std::random_device{}());
        const size_t n = files.size();
        if (initial) {
            order.clear();
            position = 0;
        } else if (order.size() >= 2 * n) {
            order.erase(order.begin(), order.begin() + n);
            position -= n;
        }
        const size_t start = order.size();
        order.resize(start + n);
        auto first = order.begin() + start;
        std::iota(first, order.end(), 0);
        std::shuffle(first, order.end(), rng);
        if (initial)
            std::iter_swap(first, std::find(first, order.end(), index));
        else if (n > 1 && *first == index)
            std::iter_swap(first, first + std::uniform_int_distribution<size_t>(1, n - 1)(rng));
    }
    void advance(bool forward) {
        if (files.size() < 2)
            throw std::runtime_error("The folder contains only one supported wallpaper.");
        if (order.empty())
            deal(true);
        if (forward) {
            if (position + 1 == order.size())
                deal(false);
            ++position;
        } else if (position) {
            --position;
        } else {
            // No earlier history yet. Bring an unplayed file to the front.
            std::rotate(order.begin(), order.end() - 1, order.end());
        }
        index = order[position];
    }
    void openAt(const Path& file) {
        if (!file.is_absolute())
            throw std::runtime_error("Select a local file using its absolute path");
        open(file.parent_path());
        auto item = std::find(files.begin(), files.end(), directory / file.filename());
        if (item == files.end())
            throw std::runtime_error("The selected file is missing from its folder");
        index = item - files.begin();
    }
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
    Time frozen{}, rotateAt{};
    size_t failedSteps = 0;
    std::unique_ptr<Playlist> retry;
    void armRotation() {
        failedSteps = 0;
        retry.reset();
        rotateAt = playlist.minutes ? now() + std::chrono::minutes(playlist.minutes) : Time{};
    }
    void skipBroken() {
        // Keep the last good image until another file is ready. Limit retries to
        // one pass through the other files, then wait for the next interval.
        if (++failedSteps >= playlist.files.size() - 1)
            armRotation();
        else
            rotateAt = now() + std::chrono::seconds(1);
    }
    Time now() const { return paused ? frozen : Clock::now(); }
    void pause(bool on) {
        if (on == paused)
            return;
        if (on) {
            frozen = Clock::now();
            if (pending && !pending->reply)
                cancel("Paused");
        } else {
            auto delta = Clock::now() - frozen;
            if (rotateAt != Time{})
                rotateAt += delta;
            std::set<Playback*> changed;
            if (common)
                changed.insert(common.get());
            for (auto& [_, s] : screens)
                if (s.source) {
                    changed.insert(s.source.get());
                    s.due += delta;
                    s.shown += delta;
                    s.transitionOrigin += delta;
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
            if (s.source)
                item["settings"] = serializeSettings(s.source->settings);
            states.push_back(item);
        }
        return {{"outputs", states},
                {"explicit_overrides", true},
                {"live_settings", true},
                {"backend", display.backend()},
                {"gpu", (const char*)glGetString(GL_RENDERER)},
                {"paused", paused},
                {"pending", pending ? pending->next->path.string() : ""},
                {"request_id", request},
                {"last_error", lastError},
                {"playlist", playlist.directory.string()},
                {"playlist_count", playlist.files.size()},
                {"playlist_active", playlist.settings.has_value()},
                {"playlist_index", playlist.index},
                {"playlist_output", playlist.output},
                {"interval_minutes", playlist.minutes}};
    }
    void savePlaylist(std::unique_ptr<Playlist> next) {
        if (!next) {
            // An unrelated single-file command must not be overwritten by an old timer.
            playlist.minutes = 0;
            playlist.settings.reset();
            playlist.output.clear();
            armRotation();
            return;
        }
        playlist = std::move(*next);
        armRotation();
        try {
            playlist.save();
        } catch (const std::exception& e) {
            lastError = "Playlist state: " + std::string(e.what());
        }
    }
    void cancel(const std::string& reason) {
        if (!pending)
            return;
        if (pending->reply)
            pending->reply->reply({{"error", reason}, {"id", pending->next->id}});
        pending.reset();
    }
    // Update each active output in place. The video stream and its clock survive
    // edits, even when different outputs share a source or playback is paused.
    void adjust(const Options& o) {
        const auto output = o.get("output");
        if (pending)
            throw std::runtime_error("Wallpaper switch pending. Wait for it to finish and edit again.");
        if (!output.empty() && !screens.contains(output))
            throw std::runtime_error("Output no longer available: " + output);
        struct Change {
            Screen* screen;
            std::shared_ptr<Playback> playback;
            Settings draw;
            std::unique_ptr<Renderer> renderer;
        };
        std::vector<Change> changes;
        bool active = false;
        for (auto& [name, screen] : screens) {
            if ((!output.empty() && name != output) || !screen.source)
                continue;
            active = true;
            const auto& old = screen.source->settings;
            auto options = parseSettings(o.values, old);
            if (options == old)
                continue;
            auto playback = std::make_shared<Playback>(*screen.source);
            playback->settings = options;
            // Show ink, fit and density immediately. Only animation edits
            // demonstrate the transition, and never animate a paused output.
            if (paused || (old.effect == options.effect && old.rtl == options.rtl &&
                           old.durationMs == options.durationMs && old.startCols == options.startCols &&
                           old.seed == options.seed))
                options.effect = Effect::None;
            changes.push_back(
                {&screen, playback, options, screen.scene->prepare(screen.picture, options)});
        }
        if (!active)
            throw std::runtime_error("No active wallpaper on the selected output.");
        auto stamp = now();
        for (auto& change : changes) {
            auto& s = *change.screen;
            s.scene->handoff(std::move(change.renderer), change.draw);
            s.source = std::move(change.playback);
            s.due = s.transitionOrigin = stamp;
            s.dirty = true;
        }
        if (output.empty() && common)
            common->settings = parseSettings(o.values, common->settings);
        if (playlist.settings && (output.empty() || output == playlist.output))
            playlist.settings = parseSettings(o.values, *playlist.settings);
        lastError.clear();
    }
    void select(Client peer, const Options& o) {
        ++request;
        const bool step = o.command == "next" || o.command == "prev";
        auto output = o.get("output", step ? playlist.output : "");
        if (!output.empty() && !screens.contains(output))
            throw std::runtime_error("Unknown output '" + output + "'. See glyphfall status");
        if (screens.empty())
            throw std::runtime_error("No configured outputs");
        std::unique_ptr<Playlist> chosen;
        Path file;
        if (o.command == "set") {
            file = o.paths[0];
            if (o.has("interval-minutes")) {
                chosen = std::make_unique<Playlist>();
                chosen->openAt(file);
            }
        } else {
            if (!peer && retry)
                chosen = std::move(retry);
            else
                chosen = std::make_unique<Playlist>(
                    pending && pending->playlist && pending->reply ? *pending->playlist : playlist);
            if (o.command == "playlist") {
                *chosen = Playlist{};
                chosen->open(o.paths[0]);
            } else {
                if (chosen->files.empty())
                    throw std::runtime_error("Apply a file from a folder or start a playlist first.");
                chosen->advance(o.command == "next");
            }
            file = chosen->files[chosen->index];
        }
        if (!peer && chosen)
            retry = std::make_unique<Playlist>(*chosen);
        if (!file.is_absolute() || !fs::is_regular_file(file))
            throw std::runtime_error("No regular local file: " + file.string());
        file = fs::canonical(file);
        auto settings = parseSettings(o.values, step && chosen->settings ? *chosen->settings : defaults);
        if (chosen) {
            if (o.has("interval-minutes"))
                chosen->minutes = integer(o.get("interval-minutes"), 0, 525600);
            if (!step && o.command == "playlist" && !o.has("interval-minutes"))
                chosen->minutes = 2;
            if (chosen->files.size() < 2)
                chosen->minutes = 0;
            if (!step) {
                if (o.command == "set" && chosen->files == playlist.files &&
                    chosen->index == playlist.index && !playlist.order.empty()) {
                    chosen->order = playlist.order;
                    chosen->position = playlist.position;
                } else {
                    chosen->deal(true);
                }
            }
            chosen->output = output;
            chosen->settings = settings;
        }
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
            if (peer)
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
        // A paused transition would freeze at t=0 on the old wallpaper.
        // Show the selected file immediately and keep the media clock paused.
        auto draw = next->settings;
        if (paused)
            draw.effect = Effect::None;
        std::map<std::string, std::unique_ptr<Renderer>> prepared;
        for (auto& [name, s] : screens)
            if (r.output.empty() || r.output == name)
                prepared[name] = s.scene->prepare(frame, draw);
        if (prepared.empty())
            throw std::runtime_error("Selected output disappeared");
        next->origin = now();
        for (auto& [name, renderer] : prepared) {
            auto& s = screens.at(name);
            s.scene->handoff(std::move(renderer), draw);
            s.source = next;
            s.dirty = true;
            s.due = s.transitionOrigin = next->origin;
            s.picture = frame;
        }
        if (r.output.empty())
            common = next;
        lastError.clear();
        savePlaylist(std::move(r.playlist));
        if (r.reply)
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
                s.due = s.transitionOrigin = now();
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
            if (o.command == "rotation") {
                int minutes = integer(o.get("interval-minutes"), 0, 525600);
                if (pending && !pending->reply)
                    cancel("Rotation changed");
                if (pending)
                    throw std::runtime_error("Wait for the current wallpaper switch to finish.");
                if (minutes && (playlist.files.size() < 2 || !playlist.settings))
                    throw std::runtime_error(
                        "Apply a wallpaper from a folder with at least two files first.");
                playlist.minutes = minutes;
                armRotation();
                lastError.clear();
            } else if (o.command == "adjust")
                adjust(o);
            else if (o.command == "stop")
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
            if (!pending && !paused && playlist.minutes && now() >= rotateAt)
                select({}, Options({"next"}));
            prepare();
        } catch (const std::exception& e) {
            lastError = e.what();
            if (!pending || !pending->reply)
                skipBroken();
            cancel(lastError);
        }
        int delay = pending ? 4 : 1000;
        if (!paused && playlist.minutes && !pending)
            delay =
                std::min(delay, int(std::clamp(std::ceil(seconds(now(), rotateAt) * 1000), 0., 1000.)));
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
                auto frame = paused && s.picture ? s.picture : stream.at(elapsed);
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
                    auto animationTime = std::max(0., seconds(s.transitionOrigin, stamp));
                    scene.draw(frame, s.dirty && animationTime < .002 ? 0. : animationTime);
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
        try {
            defaults = parseConfig(config);
        } catch (const std::exception& e) {
            throw std::runtime_error(file.string() + ": " + e.what());
        }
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
