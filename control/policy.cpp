#include <glyphfall/policy.hpp>
#include <algorithm>
#include <stdexcept>

namespace gf {
namespace {
int bounded(const Json& value, int max) {
    if (!value.is_number_integer() || value < 0 || value > max)
        throw std::invalid_argument("Invalid performance preference");
    return value.get<int>();
}
bool matches(const AppRule& rule, const Application& app) {
    if ((rule.filenameOnly ? app.filename : app.path) != rule.path)
        return false;
    switch (rule.when) {
    case Condition::Running: return true;
    case Condition::Focused: return app.focused;
    case Condition::Maximized: return app.maximized;
    case Condition::Fullscreen: return app.fullscreen;
    }
    return false;
}
} // namespace
Json policyDefaults() {
    Policy p;
    return {{"focused", p.focused}, {"maximized", p.maximized}, {"fullscreen", p.fullscreen},
            {"covered", p.covered}, {"battery", p.battery}, {"saver", p.saver},
            {"batteryFps", p.batteryFps}, {"rules", Json::array()}};
}
Policy parsePolicy(const Json& data) {
    auto config = policyDefaults();
    config.update(data);
    Policy p;
    auto action = [&](const char* key) { return Action(bounded(config.at(key), 2)); };
    p.focused = action("focused");
    p.maximized = action("maximized");
    p.fullscreen = action("fullscreen");
    p.covered = action("covered");
    p.battery = action("battery");
    p.saver = action("saver");
    p.batteryFps = bounded(config.at("batteryFps"), 240);
    const auto& rules = config.at("rules");
    if (!rules.is_array() || rules.size() > 128)
        throw std::invalid_argument("Expected up to 128 application rules");
    for (const auto& item : rules) {
        auto path = item.at("path").get<std::string>();
        if (path.empty() || path.size() > 32768 || path.find('\0') != std::string::npos)
            throw std::invalid_argument("Invalid application path");
        p.rules.push_back({path, item.at("filenameOnly").get<bool>(), item.at("enabled").get<bool>(),
                           Condition(bounded(item.at("when"), 3)), Action(bounded(item.at("action"), 2))});
    }
    return p;
}
Decision decide(const Policy& policy, const Conditions& state, bool manualPause) {
    Action action = Action::Run;
    std::string reason;
    auto apply = [&](Action candidate, std::string_view label) {
        if (candidate > action || reason.empty()) {
            action = candidate;
            reason = label;
        }
    };
    if (manualPause)
        apply(Action::Pause, "Manual pause");
    if (state.locked)
        apply(Action::Pause, "Workstation locked");
    if (state.suspended)
        apply(Action::Pause, "System suspended");
    if (state.displayOff)
        apply(Action::Pause, "Display off");
    if (state.saver)
        apply(policy.saver, "Battery saver");
    if (state.battery)
        apply(policy.battery, "On battery");

    auto found = std::ranges::find_if(policy.rules, [&](const AppRule& rule) {
        return rule.enabled && std::ranges::any_of(state.apps, [&](const Application& app) {
            return matches(rule, app);
        });
    });
    if (found != policy.rules.end()) {
        auto name = found->path.substr(found->path.find_last_of("/\\") + 1);
        apply(found->action, "Rule for " + name);
    } else {
        for (const auto& app : state.apps) {
            if (app.fullscreen)
                apply(policy.fullscreen, "Fullscreen app");
            if (app.maximized)
                apply(policy.maximized, "Maximized app");
            if (app.focused)
                apply(policy.focused, "Focused app");
        }
        if (state.covered)
            apply(policy.covered, "Desktop covered");
    }
    if (action == Action::Stop)
        reason = "Stopped · " + reason;
    else if (action == Action::Pause)
        reason = "Paused · " + reason;
    else if (!reason.empty())
        reason = "Running · " + reason;
    return {action != Action::Run, action == Action::Stop,
            state.battery ? policy.batteryFps : 0, reason};
}
} // namespace gf
