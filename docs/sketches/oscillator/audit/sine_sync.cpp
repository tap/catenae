/// @file sine_sync.cpp
/// The audit's check of how far a synced sine passes its amplitude before the clamp (the design's
/// 4.8): the case a reviewer derived, built through the skeleton's own interface, against its
/// closed form, and a search over a grid of every restart of two frames. Throwaway.
///
/// The case: the restart falls on a sample, from an angle x past a peak to x short of it. The
/// step is 0, the slope turns by 2 w sin x a frame (w the radians a frame), and the kernel puts a
/// sixth of the turn on that sample, which is then cos x + (w / 3) sin x: at most
/// sqrt(1 + w^2 / 9), where tan x = w / 3.
//
// Copyright 2026 Timothy Place

#define SKETCH_RECORD_PEAK 1

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "oscillator_sketch.h"

namespace {

using sketch::control;
using sketch::shape;
using synced = sketch::oscillator<double, 1, control::sync>;

constexpr double k_pi = 3.14159265358979323846;

/// The case built: N frames from a reset to the restart, a frequency just under `c` of Nyquist.
double built(double c) {
    constexpr int frames = 4000;
    double        f = 0.5 * c, x = 0.0;
    for (int pass = 0; pass < 8; ++pass) { // f such that `frames` of it are x / pi and whole cycles
        x              = std::atan(2.0 * k_pi * f / 3.0);
        const double k = std::floor(frames * 0.5 * c - x / k_pi);
        f              = (x / k_pi + k) / frames;
    }
    sketch::oscillator_design<double> d;
    d.form      = shape::sine;
    d.frequency = f;
    d.amplitude = 1.0;
    d.phase     = 0.25 - x / (2.0 * k_pi);
    const synced        osc{d};
    synced::state       st{};
    std::vector<double> out(frames + 2), sync(frames + 2, -0.5);
    sync[frames - 1] = 0.0; // the source reaches 0 as this frame ends: the restart is on the next sample
    sync[frames]     = 0.25;
    sync[frames + 1] = 0.5;
    osc.reset(st);
    sketch::detail::g_peak = 0.0;
    osc.generate(st, catenae::span<double>(out.data(), out.size()), catenae::span<const double>(sync.data(), sync.size()));
    return sketch::detail::g_peak - 1.0;
}

/// Every restart of a grid: the phase before it, where it falls in its frame, and, where `free`,
/// where it restarts to. Each is two frames from a state set directly.
double searched(double c, bool free_start) {
    const double f      = 0.5 * c - 1.0e-9;
    double       worst  = 0.0;
    const int    starts = free_start ? 256 : 1;
    for (int s = 0; s < starts; ++s) {
        sketch::oscillator_design<double> d;
        d.form      = shape::sine;
        d.frequency = f;
        d.amplitude = 1.0;
        d.phase     = static_cast<double>(s) / 256.0;
        const synced osc{d};
        for (int p = 0; p < 1024; ++p) {
            for (int q = 0; q <= 64; ++q) {
                const double  dm = static_cast<double>(q) / 64.0; // the part of the frame after the restart
                synced::state st{};
                osc.reset(st);
                st.phase  = static_cast<std::uint32_t>(p) << 22;
                st.fresh  = 0;
                st.source = sketch::detail::phase_of(-(1.0 - dm) * 0.5 - (q == 64 ? 1.0e-9 : 0.0));
                double       out[2];
                const double sync[2] = {dm * 0.5, 0.75};
                sketch::detail::g_peak = 0.0;
                osc.generate(st, catenae::span<double>(out, 2), catenae::span<const double>(sync, 2));
                worst = sketch::detail::g_peak - 1.0 > worst ? sketch::detail::g_peak - 1.0 : worst;
            }
        }
    }
    return worst;
}

} // namespace

int main() {
    std::printf("a synced sine before the clamp, over its amplitude, less 1 (double):\n");
    std::printf("  %-22s %-12s %-12s %-12s %-12s %s\n", "every frequency within", "closed form", "built", "grid", "grid, phase 0", "the design's");
    const double cs[]     = {0.125, 0.25, 0.5, 1.0};
    const double quoted[] = {0.0027, 0.015, 0.12, 0.39};
    for (int i = 0; i < 4; ++i) {
        const double c = cs[i], w = k_pi * c;
        std::printf("  %-22.3f %-12.4f %-12.4f %-12.4f %-12.4f %.4f\n", c, std::sqrt(1.0 + w * w / 9.0) - 1.0, built(c), searched(c, true),
                    searched(c, false), quoted[i]);
    }
    return 0;
}
