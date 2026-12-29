// Copyright 2026 Timothy Place

/// @file float_probe.cpp
/// @brief An image that uses the whole seam in `float`, some of it at build time and all of it at
/// run time, for catenae's link-stage gate to read: it must link no software double.
///
/// Throwaway (docs/sketches/multiband). Its numbers come through volatiles, so the makers, the
/// conversion, the tangent and the derived words all run on the target. It prints nothing, since
/// the C library's printf brings software double of its own: its result is its exit status, 0
/// where the run-time lists are the constants' bits, and a checksum left in a volatile.
/// SKETCH_PROBE_DOUBLE=1 adds one tangent in double, the image the gate must refuse where double
/// is software. seam/README.md has the commands.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "sketch/bands.h"
#include "sketch/nodes.h"

#ifndef SKETCH_PROBE_DOUBLE
#define SKETCH_PROBE_DOUBLE 0
#endif

namespace {

    volatile float s_low  = 31.5f;
    volatile float s_high = 16000.0f;
    volatile float s_rate = 48000.0f;

    volatile std::uint32_t s_checksum = 0;

    // The same list as a constant, in ROM.
    constexpr auto k_octaves = sketch::standard_bands<10>(31.5f, 16000.0f);
    constexpr auto k_at_48k  = sketch::at_rate<float>(*k_octaves, 48000.0f);
    constexpr auto k_splits  = sketch::crossover_frequencies(*k_at_48k);
    constexpr auto k_side    = sketch::split_sections<float, 4>();
    constexpr auto k_pass    = sketch::allpass_sections<float, 4>();

    std::uint32_t mixed(std::uint32_t hash, float value) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(float));
        return (hash ^ bits) * 16777619u;
    }

} // namespace


int main() {
    const float low  = s_low;
    const float high = s_high;
    const float rate = s_rate;

    const auto standard = sketch::standard_bands<10>(low, high);
    const auto plain    = sketch::spaced_bands<24>(low, high);
    if (!standard.has_value() || !plain.has_value()) {
        return 2;
    }
    const auto here = sketch::at_rate<float>(*standard, rate);
    const auto wide = sketch::at_rate<float>(plain->with_q(20.0f), rate);
    if (!here.has_value() || !wide.has_value()) {
        return 3;
    }
    const auto splits = sketch::crossover_frequencies(*here);

    std::uint32_t hash = 2166136261u;
    bool          same = true;
    for (std::size_t i = 0; i < splits.size(); ++i) {
        same = same && splits[i] == k_splits[i];
    }

    // A two-way split of order 4 at each crossover, and its all-pass, over one impulse; then a
    // split of order 3, whose first section is the first-order one.
    for (const float corner : splits) {
        const float                        g = sketch::g_of(corner);
        std::array<sketch::pair<float>, 2> low_ic{};
        std::array<sketch::pair<float>, 2> high_ic{};
        sketch::pair<float>                pass_ic{};
        float                              one_ic = 0.0f;
        const float                        big    = sketch::one_pole_derived(g);
        for (int n = 0; n < 64; ++n) {
            const float x = n == 0 ? 1.0f : 0.0f;
            float       l = x;
            float       h = x;
            for (std::size_t s = 0; s < k_side.size(); ++s) {
                const auto derived = sketch::two_pole_derived(g, k_side[s].k);
                l                  = sketch::two_pole_tick(g, k_side[s].k, derived, low_ic[s], l).low;
                h                  = sketch::two_pole_tick(g, k_side[s].k, derived, high_ic[s], h).high;
            }
            const auto derived = sketch::two_pole_derived(g, k_pass[0].k);
            const auto nodes   = sketch::two_pole_tick(g, k_pass[0].k, derived, pass_ic, x);
            const auto first   = sketch::one_pole_tick(big, one_ic, x);
            hash               = mixed(hash, l);
            hash               = mixed(hash, h);
            hash               = mixed(hash, sketch::two_pole_allpass(k_pass[0].k, x, nodes));
            hash               = mixed(hash, sketch::one_pole_allpass(first));
        }
        same = same && sketch::two_pole_accepted(g, k_side[0].k);
    }
    for (const float centre : wide->centre) {
        hash = mixed(hash, sketch::g_of(centre));
        hash = mixed(hash, sketch::g_fit(centre));
    }
#if SKETCH_PROBE_DOUBLE
    hash = mixed(hash, static_cast<float>(sketch::g_of(static_cast<double>(low) / 96000.0)));
#endif
    s_checksum = hash;
    return same ? 0 : 1;
}
