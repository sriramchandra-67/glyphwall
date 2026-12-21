#include <glyphfall/core.hpp>
#include <algorithm>
#include <cmath>

namespace gf {
int automaticColumns(Size size, const Settings& s) {
    return std::min(s.maxCols, std::max(80, (size.w + 3) / 6));
}

Stage stage(double elapsed, const Settings& s, Size size) {
    const int target = s.cols > 0 ? s.cols : automaticColumns(size, s);
    const int start = std::clamp(s.startCols, 1, target);
    const bool direct = s.effect == Effect::None || s.durationMs <= 0;
    double t = direct ? 2.8 : std::clamp(elapsed * 2800.0 / s.durationMs, 0.0, 2.8);
    // Rescaling a scrubbed timestamp may leave it one ULP before a cut.
    for (double cut : {1.25, 1.55, 2.7, 2.8})
        if (std::abs(t - cut) < 1.e-12)
            t = cut;
    if (t >= 2.7)
        return {target, target, 0, t, t >= 2.8 ? "steady" : "resolved"};
    if (t < 1.25)
        return {start, start, 0, t, s.effect == Effect::Wipe ? "wipe" : "fall"};
    if (t <= 1.55 || start == target)
        return {start, start, 0, t, "hold"};

    const double u = (t - 1.55) / 1.15;
    const double logWidth = std::lerp(std::log(start), std::log(target), u * u * (3 - 2 * u));
    // Alternate 3:2 and 4:3 steps. Skip nearly duplicate levels at custom endpoints.
    int a = start, b = target;
    for (int64_t base = 5; base < target; base *= 2) {
        for (int64_t n : {base, 3 * base / 2}) {
            if (n < start * 1.125 || n > target / 1.125)
                continue;
            if (std::log(n) <= logWidth)
                a = int(n);
            else
                b = std::min(b, int(n));
        }
    }
    const double blend = (logWidth - std::log(a)) / std::log(double(b) / a);
    return {a, b, float(std::clamp(blend, 0.0, 1.0)), t, "refine"};
}
} // namespace gf
