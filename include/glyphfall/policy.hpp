#pragma once
#include <glyphfall/app.hpp>

namespace gf {
// Stable preference values, ordered by resource savings.
enum class Action { Run, Pause, Stop };
enum class Condition { Running, Focused, Maximized, Fullscreen };
struct AppRule {
    std::string path;
    bool filenameOnly, enabled;
    Condition when;
    Action action;
};
struct Policy {
    Action focused = Action::Run, maximized = Action::Pause, fullscreen = Action::Pause,
           covered = Action::Pause, battery = Action::Pause, saver = Action::Pause;
    int batteryFps = 0;
    std::vector<AppRule> rules; // Highest priority first.
};
struct Application {
    std::string path, filename;
    bool focused = false, maximized = false, fullscreen = false;
};
struct Conditions {
    bool locked = false, displayOff = false, suspended = false;
    bool battery = false, saver = false, covered = false;
    std::vector<Application> apps;
};
struct Decision {
    bool paused = false, unload = false;
    int fpsCap = 0;
    std::string reason;
    bool operator==(const Decision&) const = default;
};
Policy parsePolicy(const Json& config);
Json policyDefaults();
// Paths and filenames are normalized by the platform before matching.
Decision decide(const Policy&, const Conditions&, bool manualPause);

class PowerMonitor {
    struct Impl;
    std::unique_ptr<Impl> p;
  public:
    PowerMonitor();
    ~PowerMonitor();
    Decision evaluate(bool manualPause);
};
} // namespace gf
