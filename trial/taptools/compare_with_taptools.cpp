/// @file compare_with_taptools.cpp
/// @brief The trial's stage against TapTools' own kernel, sample for sample: built only where
/// a TapTools checkout is given (trial/CMakeLists.txt, CATENAE_TRIAL_TAPTOOLS), at C++20, which
/// TapTools needs and catenae's headers compile at.
//
// Copyright 2026 Timothy Place
//
// Each scenario runs TapTools' kernel in double and the trial's stage in double over the same
// input, a setter called between 64-frame buffers on both, and counts the samples that are not
// bit for bit the same. The float stage is run beside them and its largest distance from
// TapTools' double printed, a number and not a gate. The exit status is 0 when every double
// scenario has no differing sample.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "trial/taptools/delay_line.h"
#include "trial/taptools/taptools_kernels.h"

namespace {

    using namespace catenae_trial;
    namespace tt = tap::tools;

    constexpr std::size_t k_block  = 64;
    constexpr std::size_t k_blocks = 120;
    constexpr std::size_t k_frames = k_block * k_blocks;
    constexpr double      k_pi     = 3.14159265358979323846;

    int g_failures = 0;

    /// Noise in (-1, 1) from a 32-bit LCG: the same input for both sides.
    std::vector<double> noise(std::size_t n, std::uint32_t seed) {
        std::vector<double> v(n);
        for (double& x : v) {
            seed = seed * 1664525u + 1013904223u;
            x    = static_cast<double>(seed) / 2147483648.0 - 1.0;
        }
        return v;
    }

    bool same_bits(double a, double b) {
        return std::memcmp(&a, &b, sizeof(double)) == 0;
    }

    void report(const char* what, const std::vector<double>& ours, const std::vector<double>& theirs,
                const std::vector<float>& in_float) {
        std::size_t differing = 0;
        double      worst     = 0.0;
        for (std::size_t i = 0; i < theirs.size(); ++i) {
            differing += same_bits(ours[i], theirs[i]) ? 0u : 1u;
            worst = std::fmax(worst, std::fabs(ours[i] - theirs[i]));
        }
        double worst_float = 0.0;
        for (std::size_t i = 0; i < in_float.size() && i < theirs.size(); ++i) {
            worst_float = std::fmax(worst_float, std::fabs(static_cast<double>(in_float[i]) - theirs[i]));
        }
        std::printf("%-44s double: %zu of %zu samples differ (worst %.3g)", what, differing, theirs.size(), worst);
        if (!in_float.empty()) {
            std::printf("; float within %.3g", worst_float);
        }
        std::printf("\n");
        g_failures += differing != 0 ? 1 : 0;
    }

    // ---- delay ----

    delay_params delay_at(int block, delay_interp interp) {
        delay_params p = delay_defaults;
        p.interp       = interp;
        p.time_ms      = 10.0;
        p.feedback     = 0.5;
        p.mix          = 50.0;
        if (block >= 20) {
            p.time_ms = 37.3;
        }
        if (block >= 50) {
            p.feedback = 0.95;
            p.mix      = 100.0;
        }
        if (block >= 80) {
            p.time_ms = 0.01;
            p.mix     = 20.0;
        }
        return p;
    }

    void theirs_set(tt::delay::line& k, const delay_params& p, const delay_params* was = nullptr) {
        k.set_interp(static_cast<int>(p.interp));
        if (was == nullptr || p.time_ms != was->time_ms) {
            k.set_time_ms(p.time_ms);
        }
        if (was == nullptr || p.feedback != was->feedback) {
            k.set_feedback(p.feedback);
        }
        if (was == nullptr || p.mix != was->mix) {
            k.set_mix(p.mix);
        }
    }

    template <typename S, std::size_t MaxFrames, bool Modulated>
    std::vector<S> run_delay(double rate, delay_interp interp, const std::vector<double>& in) {
        constexpr std::size_t width = Modulated ? 2 : 1;
        using stage_t               = delay_line<S, 1, MaxFrames, Modulated>;
        stage_t stage{*delay_design<S>::from_spec(delay_at(0, interp), rate)};
        auto    st = std::make_unique<typename stage_t::state>();
        stage.reset(*st);
        catenae::no_workspace ws{};
        std::vector<S>        x(in.begin(), in.end());
        std::vector<S>        out(k_frames);
        for (std::size_t b = 0; b < k_blocks; ++b) {
            stage.set_design(*delay_design<S>::from_spec(delay_at(static_cast<int>(b), interp), rate));
            static_cast<void>(stage.run(*st, ws,
                                        catenae::span<const S>(x.data() + b * k_block * width, k_block * width),
                                        catenae::span<S>(out.data() + b * k_block, k_block)));
        }
        return out;
    }

    /// At `rate`, with the 100 ms TapTools is prepared for as `MaxFrames`: a type for each rate.
    template <std::size_t MaxFrames>
    void compare_delay(double rate, delay_interp interp) {
        const std::vector<double> in = noise(k_frames, 31u);
        tt::delay::line           k;
        // TapTools snaps its ramps at prepare(): the targets go in first, as a wrapper sets them.
        theirs_set(k, delay_at(0, interp));
        k.prepare(rate, 100.0);
        std::vector<double> theirs(k_frames);
        for (std::size_t b = 0; b < k_blocks; ++b) {
            if (b > 0) {
                const delay_params was = delay_at(static_cast<int>(b) - 1, interp);
                theirs_set(k, delay_at(static_cast<int>(b), interp), &was);
            }
            for (std::size_t f = b * k_block; f < (b + 1) * k_block; ++f) {
                theirs[f] = k.process(in[f]);
            }
        }
        char what[64];
        std::snprintf(what, sizeof what, "delay, %s, at %.0f Hz (%zu frames)",
                      interp == delay_interp::hermite ? "Hermite" : "truncated", rate, MaxFrames);
        report(what, run_delay<double, MaxFrames, false>(rate, interp, in), theirs,
               run_delay<float, MaxFrames, false>(rate, interp, in));
    }

    void compare_delay_modulated() {
        constexpr double    rate = 48000.0;
        std::vector<double> in   = noise(k_frames * 2, 55u);
        for (std::size_t f = 0; f < k_frames; ++f) {
            in[2 * f + 1] = 20.0 + 15.0 * std::sin(2.0 * k_pi * 0.7 * static_cast<double>(f) / rate);
        }
        tt::delay::line k;
        theirs_set(k, delay_at(0, delay_interp::hermite));
        k.prepare(rate, 100.0);
        std::vector<double> theirs(k_frames);
        for (std::size_t b = 0; b < k_blocks; ++b) {
            if (b > 0) {
                const delay_params was = delay_at(static_cast<int>(b) - 1, delay_interp::hermite);
                theirs_set(k, delay_at(static_cast<int>(b), delay_interp::hermite), &was);
            }
            for (std::size_t f = b * k_block; f < (b + 1) * k_block; ++f) {
                theirs[f] = k.process(in[2 * f], in[2 * f + 1]);
            }
        }
        report("delay, signal-rate time, at 48000 Hz", run_delay<double, 4800, true>(rate, delay_interp::hermite, in),
               theirs, {});
    }

} // namespace


int main() {
    compare_delay<4410>(44100.0, delay_interp::hermite);
    compare_delay<4800>(48000.0, delay_interp::hermite);
    compare_delay<9600>(96000.0, delay_interp::hermite);
    compare_delay<4800>(48000.0, delay_interp::truncated);
    compare_delay_modulated();
    std::printf("CATENAE_TRIAL_COMPARE scenarios_failing=%d\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
