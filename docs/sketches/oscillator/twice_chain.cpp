/// @file twice_chain.cpp
/// The chain the design's 4.5 names for fewer aliases, run: the skeleton's oscillator at twice the
/// rate into the library's `down2<float, 2>` and `iir_down2<float, 2>`, each at its defaults (the
/// economy profile; `iir_down2`'s is the nonlinear-phase variant). Throwaway.
//
// Copyright 2026 Timothy Place
//
//   build-oscillator/twice_chain                   the largest sample a unit amplitude leaves, and each
//                                                  decimator's gain where a line folds onto 18 to 22 kHz
//   build-oscillator/twice_chain lines D K...      for model.py chain: a saw on each bin K of 65536 frames at
//                                                  the output's rate, through decimator D (0 down2, 1
//                                                  iir_down2), 65536 output frames of one channel each, as
//                                                  raw floats on the standard output
//
// It is the audit's twice_peak.cpp (audit/), with the second form added.

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

#include "catenae/chain.h"
#include "catenae/emit.h"
#include "catenae/iir_halfband.h"
#include "catenae/resample.h"
#include "catenae/tone.h"
#include "oscillator_sketch.h"

namespace {

using shape = sketch::oscillator_shape;

constexpr double      k_rate   = 48000.0;
constexpr std::size_t k_frames = 64;   // output frames a call
constexpr std::size_t k_skip   = 1024; // output frames before the largest is looked for
constexpr std::size_t k_run    = 4096;
constexpr std::size_t k_period = 65536; // model.py's N: the frames of a measured period at the output's rate
constexpr std::size_t k_settle = 16384; // output frames before a period is kept

std::uint64_t g_seed = 0x9E3779B97F4A7C15u;

double uniform() noexcept {
    g_seed ^= g_seed << 13;
    g_seed ^= g_seed >> 7;
    g_seed ^= g_seed << 17;
    return static_cast<double>(g_seed >> 11) / 9007199254740992.0;
}

/// The largest magnitude a chain's output reaches after `k_skip` frames, and its RMS over them.
template <typename Path>
std::array<double, 2> run(const Path& path) {
    static catenae::memory_of<Path>     memory{};
    std::array<float, 2 * k_frames * 2> in{};
    std::array<float, k_frames * 2>     out{};
    double                              largest = 0.0, power = 0.0;
    std::size_t                         counted = 0;
    path.reset(memory.state);
    for (std::size_t done = 0; done < k_run; done += k_frames) {
        const std::size_t made = path.process(memory, in, out);
        if (done >= k_skip) {
            for (std::size_t n = 0; n < 2 * made; n += 2) {
                const double v = std::fabs(static_cast<double>(out[n]));
                largest        = v > largest ? v : largest;
                power += v * v;
                ++counted;
            }
        }
    }
    return {largest, std::sqrt(power / static_cast<double>(counted))};
}

template <typename Decimator>
void peaks(const char* name, int designs) {
    std::printf("  into %s, %d designs a row, 20 Hz to 20 kHz of 48 kHz, unit amplitude:\n", name, designs);
    const struct {
        const char* what;
        shape       form;
        double      low, high; // the width's range
    } rows[] = {{"saw", shape::saw, 0.5, 0.5},
                {"pulse, width 0.5", shape::pulse, 0.5, 0.5},
                {"pulse, width 0.05 to 0.95", shape::pulse, 0.05, 0.95},
                {"triangle", shape::triangle, 0.5, 0.5}};
    for (const auto& row : rows) {
        double largest = 0.0, at = 0.0, at_width = 0.0;
        for (int i = 0; i < designs; ++i) {
            const double hz    = 20.0 * std::pow(1000.0, uniform());
            const double width = row.low + (row.high - row.low) * uniform();
            sketch::oscillator_design<float> d;
            d.shape     = row.form;
            d.frequency = hz / (2.0 * k_rate);
            d.amplitude = 1.0f;
            d.width     = width;
            const auto path = catenae::emit{sketch::oscillator<float, 2>{d}} | Decimator{};
            const auto got  = run(path);
            if (got[0] > largest) {
                largest = got[0], at = hz, at_width = width;
            }
        }
        std::printf("    %-28s largest %.4f  (at %.1f Hz, width %.3f)\n", row.what, largest, at, at_width);
    }
}

template <typename Decimator>
double gain_db(double hz) {
    const auto path = catenae::emit{catenae::tone<float, 2>{hz / (2.0 * k_rate), 1.0f}} | Decimator{};
    return 20.0 * std::log10(run(path)[1] * std::sqrt(2.0));
}

/// A saw on bin `k` of `k_period` output frames, through the chain: a period of one channel, written raw.
template <typename Decimator>
void lines(long k) {
    sketch::oscillator_design<float> d;
    d.frequency = static_cast<double>(k) / static_cast<double>(2 * k_period); // k cycles in a period, at twice the rate
    d.amplitude = 1.0f;
    const auto path = catenae::emit{sketch::oscillator<float, 2>{d}} | Decimator{};
    static catenae::memory_of<decltype(path)> memory{};
    std::array<float, 2 * k_frames * 2>       in{};
    std::array<float, k_frames * 2>           out{};
    std::vector<float>                        kept;
    kept.reserve(k_period);
    path.reset(memory.state);
    for (std::size_t done = 0; done < k_settle + k_period; done += k_frames) {
        const std::size_t made = path.process(memory, in, out);
        if (made != k_frames) {
            std::fprintf(stderr, "twice_chain: a call made %zu frames\n", made);
            std::exit(1);
        }
        if (done >= k_settle) {
            for (std::size_t n = 0; n < 2 * made; n += 2) {
                kept.push_back(out[n]);
            }
        }
    }
    std::fwrite(kept.data(), sizeof(float), kept.size(), stdout);
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 2 && std::string_view(argv[1]) == "lines") {
        for (int i = 3; i < argc; ++i) {
            if (std::atoi(argv[2]) == 0) {
                lines<catenae::down2<float, 2>>(std::atol(argv[i]));
            }
            else {
                lines<catenae::iir_down2<float, 2>>(std::atol(argv[i]));
            }
        }
        return 0;
    }
    const int designs = argc > 1 ? std::atoi(argv[1]) : 2000;
    std::printf("the skeleton at 96 kHz into a decimator by 2, the largest sample after %zu output frames:\n", k_skip);
    peaks<catenae::down2<float, 2>>("down2<float, 2>", designs);
    peaks<catenae::iir_down2<float, 2>>("iir_down2<float, 2>", designs);
    std::printf("each decimator's gain for a tone at the higher rate, dB, by the output's RMS:\n");
    std::printf("    %9s  %10s  %10s\n", "Hz", "down2", "iir_down2");
    for (const double hz : {20000.0, 24000.0, 26000.0, 27000.0, 27981.0, 28976.0, 29529.0, 30000.0, 32000.0}) {
        std::printf("    %9.0f  %10.1f  %10.1f\n", hz, gain_db<catenae::down2<float, 2>>(hz), gain_db<catenae::iir_down2<float, 2>>(hz));
    }
    return 0;
}
