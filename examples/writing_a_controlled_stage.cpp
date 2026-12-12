/// @file writing_a_controlled_stage.cpp
/// @brief A stage with a control of one's own, in a chain beside the library's, its control made by
/// a chain of the library's: a tremolo (guide: Writing a controlled stage).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>

#include "catenae/compiler.h"
#include "tremolo.h"

namespace {

    // ANCHOR: memory
    // The memory of each chain, static.
    CATENAE_CONSTINIT catenae::memory_of<example::tremolo_t> s_tremolo{};
    CATENAE_CONSTINIT catenae::memory_of<decltype(example::depth)> s_depth{};
    // ANCHOR_END: memory

    // ANCHOR: callback
    // A callback of 64 frames: the level first, a value a frame, then the amplifier with it.
    void callback(const std::array<float, 64 * 2>& in, std::array<float, 64 * 2>& out,
                  std::array<float, 64>& level) noexcept {
        static constexpr std::array<float, 64> clock{};
        example::depth.process(s_depth, clock, level);
        example::tremolo.process(s_tremolo, in, out,
                                 catenae::control<example::amplifier<2>, catenae::unit::level>(level));
    }
    // ANCHOR_END: callback

} // namespace


int main() {
    example::tremolo.reset(s_tremolo.state);
    example::depth.reset(s_depth.state);

    // A second of a full-scale 440 Hz tone in both channels, in 750 callbacks: the loudest and the
    // quietest callback by their largest sample.
    std::array<float, 128> in{};
    std::array<float, 128> out{};
    std::array<float, 64>  level{};
    double                 phase    = 0.0;
    float                  loudest  = 0.0f;
    float                  quietest = 1.0f;
    for (std::size_t call = 0; call < 48000 / 64; ++call) {
        for (std::size_t f = 0; f < 64; ++f) {
            const auto v  = static_cast<float>(std::sin(phase));
            in[2 * f]     = v;
            in[2 * f + 1] = v;
            phase += 2.0 * 3.14159265358979323846 * 440.0 / 48000.0;
        }
        callback(in, out, level);
        float largest = 0.0f;
        for (const float y : out) {
            largest = std::fmax(largest, std::fabs(y));
        }
        loudest  = std::fmax(loudest, largest);
        quietest = std::fmin(quietest, largest);
    }

    // The gain's half at the level's crest, near 1; and near silence at its trough, near 0.
    std::printf("tremolo: the loudest callback's largest sample %.4f, the quietest's %.1e\n",
                static_cast<double>(loudest), static_cast<double>(quietest));
    const bool ok = loudest > 0.49f && loudest <= 0.5f && quietest < 0.001f;
    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
