/// @file compare_with_taptools.cpp
/// @brief The trial's stages against TapTools' own kernels, sample for sample: built only where
/// a TapTools checkout is given (trial/CMakeLists.txt, CATENAE_TRIAL_TAPTOOLS), at C++20, which
/// TapTools needs and catenae's headers compile at.
//
// Copyright 2026 Timothy Place
//
// Each scenario runs a TapTools kernel in double and the trial's stage in double over the same
// input, a setter called between 64-frame blocks on both, and counts the samples that are not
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
#include "trial/taptools/vco.h"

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
        stage_t stage{*delay_design<S>::make(delay_at(0, interp), rate)};
        auto    st = std::make_unique<typename stage_t::state>();
        stage.reset(*st);
        catenae::no_workspace ws{};
        std::vector<S>        x(in.begin(), in.end());
        std::vector<S>        out(k_frames);
        for (std::size_t b = 0; b < k_blocks; ++b) {
            stage.set_design(*delay_design<S>::make(delay_at(static_cast<int>(b), interp), rate));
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

    // ---- vco ----

    vco_params vco_at(int block, double shape, bool character) {
        vco_params p       = vco_defaults;
        p.value[vco_shape] = shape;
        p.value[vco_gain]  = -6.0;
        if (character) {
            p.value[vco_drift]         = 30.0;
            p.value[vco_jitter]        = 8.0;
            p.value[vco_imperfect]     = 0.6;
            p.value[vco_track]         = 3.0;
            p.value[vco_vibrato]       = 20.0;
            p.value[vco_vibrato_delay] = 15.0;
        }
        if (block >= 15) {
            p.value[vco_frequency] = 440.0;
            p.value[vco_pw]        = 20.0;
        }
        if (block >= 45) {
            p.value[vco_frequency] = 1234.5;
            p.value[vco_detune]    = -40.0;
            p.value[vco_bend]      = 2.0;
            p.value[vco_shape]     = shape < 2.5 ? shape + 0.5 : shape - 0.5;
        }
        if (block >= 90) {
            p.value[vco_frequency] = 55.0;
            p.value[vco_gain]      = 0.0;
        }
        return p;
    }

    void theirs_set(tt::vco::vco_osc& k, const vco_params& p, const vco_params* was = nullptr) {
        for (std::size_t i = 0; i < vco_parameters; ++i) {
            if (was == nullptr || p.value[i] != was->value[i]) {
                k.set_param(static_cast<int>(i), p.value[i]);
            }
        }
    }

    template <typename S>
    std::vector<S> run_vco(double rate, double shape, bool character, std::uint32_t seed,
                           const std::vector<double>* fm_sync) {
        const auto design = [&](std::size_t b) {
            return *vco_design<S>::make(vco_at(static_cast<int>(b), shape, character), rate, seed);
        };
        std::vector<S> out(k_frames);
        vco_state<S>   st{};
        if (fm_sync == nullptr) {
            vco<S> g{design(0)};
            g.reset(st);
            for (std::size_t b = 0; b < k_blocks; ++b) {
                g.set_design(design(b));
                g.generate(st, catenae::span<S>(out.data() + b * k_block, k_block));
            }
        }
        else {
            vco_driven<S> stage{design(0)};
            stage.reset(st);
            catenae::no_workspace ws{};
            std::vector<S>        x(fm_sync->begin(), fm_sync->end());
            for (std::size_t b = 0; b < k_blocks; ++b) {
                stage.set_design(design(b));
                static_cast<void>(stage.run(st, ws, catenae::span<const S>(x.data() + b * k_block * 2, k_block * 2),
                                            catenae::span<S>(out.data() + b * k_block, k_block)));
            }
        }
        return out;
    }

    void compare_vco(double rate, double shape, bool character, bool driven) {
        constexpr std::uint32_t seed = 12345u;
        std::vector<double>     fm_sync(k_frames * 2, 0.0);
        if (driven) {
            for (std::size_t f = 0; f < k_frames; ++f) {
                const double t     = static_cast<double>(f) / rate;
                fm_sync[2 * f]     = 50.0 * std::sin(2.0 * k_pi * 110.0 * t);
                fm_sync[2 * f + 1] = std::sin(2.0 * k_pi * 300.0 * t + 1.0);
            }
        }
        tt::vco::vco_osc k;
        k.set_seed(seed);
        theirs_set(k, vco_at(0, shape, character));
        k.prepare(rate);
        std::vector<double> theirs(k_frames);
        for (std::size_t b = 0; b < k_blocks; ++b) {
            if (b > 0) {
                const vco_params was = vco_at(static_cast<int>(b) - 1, shape, character);
                theirs_set(k, vco_at(static_cast<int>(b), shape, character), &was);
            }
            for (std::size_t f = b * k_block; f < (b + 1) * k_block; ++f) {
                theirs[f] = driven ? k.process(fm_sync[2 * f], fm_sync[2 * f + 1]) : k.process();
            }
        }
        char what[64];
        std::snprintf(what, sizeof what, "vco shape %.1f%s%s at %.0f Hz", shape, character ? ", character" : "",
                      driven ? ", FM and sync" : "", rate);
        report(what, run_vco<double>(rate, shape, character, seed, driven ? &fm_sync : nullptr), theirs,
               run_vco<float>(rate, shape, character, seed, driven ? &fm_sync : nullptr));
    }

} // namespace


int main() {
    compare_delay<4410>(44100.0, delay_interp::hermite);
    compare_delay<4800>(48000.0, delay_interp::hermite);
    compare_delay<9600>(96000.0, delay_interp::hermite);
    compare_delay<4800>(48000.0, delay_interp::truncated);
    compare_delay_modulated();
    for (const double rate : {44100.0, 48000.0, 96000.0}) {
        for (const double shape : {0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0}) {
            compare_vco(rate, shape, false, false);
            compare_vco(rate, shape, true, false);
        }
        compare_vco(rate, 2.0, false, true);
        compare_vco(rate, 3.0, true, true);
        compare_vco(rate, 0.5, true, true);
    }
    std::printf("CATENAE_TRIAL_COMPARE scenarios_failing=%d\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
