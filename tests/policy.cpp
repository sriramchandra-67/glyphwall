#include <glyphfall/policy.hpp>
#include <cassert>

using namespace gf;
int main() {
    auto policy = parsePolicy(policyDefaults());
    Conditions state;
    assert(!decide(policy, state, false).paused);
    state.apps.push_back({"C:/GAMES/DUEL.EXE", "DUEL.EXE", true, false, false});
    assert(!decide(policy, state, false).paused);
    state.apps.front().fullscreen = true;
    assert(decide(policy, state, false).paused);
    state.covered = true;

    policy.rules.push_back({"C:/GAMES/DUEL.EXE", false, true, Condition::Fullscreen, Action::Run});
    assert(!decide(policy, state, false).paused);
    policy.batteryFps = 18;
    state.battery = true;
    auto decision = decide(policy, state, false);
    assert(decision.paused && !decision.unload && decision.fpsCap == 18);
    policy.battery = Action::Run;
    assert(!decide(policy, state, false).paused);
    state.saver = true;
    assert(decide(policy, state, false).paused);
    state.saver = state.battery = false;
    assert(decide(policy, state, false).fpsCap == 0);
    for (auto flag : {&state.locked, &state.displayOff, &state.suspended}) {
        *flag = true;
        assert(decide(policy, state, false).paused);
        *flag = false;
        assert(decide(policy, state, true).paused);
        assert(!decide(policy, state, false).paused);
    }
    state.apps.push_back({"", "EDITOR.EXE"});
    policy.rules.push_back({"EDITOR.EXE", true, true, Condition::Running, Action::Stop});
    assert(!decide(policy, state, false).paused); // First matching app wins.
    std::swap(policy.rules[0], policy.rules[1]);
    for (int i = 0; i < 10; ++i) {
        assert(decide(policy, state, true).unload);
        state.apps.pop_back();
        assert(!decide(policy, state, true).unload);
        assert(decide(policy, state, true).paused);
        state.apps.push_back({"", "EDITOR.EXE"});
    }
    policy.rules.front().enabled = false;
    assert(!decide(policy, state, false).paused);
    state.apps.front().path.clear(); // No implicit filename fallback.
    assert(decide(policy, state, false).paused);
    state.apps.clear();
    assert(decide(policy, state, false).paused); // AC reconnected, still covered.
    state.covered = false;
    assert(!decide(policy, state, false).paused);
    auto data = policyDefaults();
    data["rules"].push_back({{"path", "C:/一/APP.EXE"}, {"when", 2}, {"action", 2},
                             {"enabled", true}, {"filenameOnly", false}});
    assert(parsePolicy(data).rules.front().when == Condition::Maximized);
    for (auto invalid : {Json{{"rules", false}}, Json{{"batteryFps", 241}},
                         Json{{"battery", -1}}, Json{{"saver", 1.5}}}) {
        bool rejected = false;
        try {
            parsePolicy(invalid);
        } catch (const std::exception&) {
            rejected = true;
        }
        assert(rejected);
    }
}
