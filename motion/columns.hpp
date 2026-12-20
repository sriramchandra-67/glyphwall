#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace gf::motion {
struct Column {
    float offset, trail, previous, lag;
};
static_assert(sizeof(Column) == 4 * sizeof(float));

// Stateless integer mixer. Seeking and changing frame cadence cannot perturb the partition.
inline uint32_t scramble(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

inline void columns(std::vector<Column>& out, int count, uint32_t seed, double time) {
    out.resize(count);
    for (int col = 0; col < count;) {
        const uint32_t key = scramble(seed ^ uint32_t(col));
        auto noise = [key](uint32_t channel) {
            return double(scramble(key + channel * 0x9e3779b9u) >> 8) / 16777216.0;
        };
        const int span = noise(0) < 0.79 ? 1 + int(3 * noise(1)) : 4 + int(6 * noise(1));
        const int width = std::max(1, (span * count + 160) / 320);
        const double delay = .22 * noise(2);
        const double travel = .68 + .30 * noise(3);
        const double trail = .04 + .19 * noise(4);
        auto displacement = [&](double t) {
            const double u = std::clamp((t - delay) / travel, 0.0, 1.0);
            return float((1 + trail) * u * (.18 + .82 * u));
        };
        // Negative old UVs reveal the new image. The preceding offset gates a
        // short substitution window without maintaining a frame history.
        float y = displacement(time);
        float previous = displacement(time - .1);
        float lag = float(.32 + .40 * noise(5));
        for (int j = 0; j < width && col < count; ++j, ++col) {
            float variation = float(noise(6 + j) - .5);
            float edge = float(trail) * (1 + .12f * variation);
            // All trail fragments have left the screen when u reaches 1.
            out[col] = {y, std::min(float(trail), edge), previous, lag + .19f * variation};
        }
    }
}
} // namespace gf::motion
