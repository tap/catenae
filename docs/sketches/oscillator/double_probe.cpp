/// @file double_probe.cpp
/// Whether a float image links software double: one free oscillator, or the library's tone, its
/// design a constant or made at run time from a value the compiler cannot see. No standard
/// output, so the image has what the generator needs and nothing else. Throwaway.
//
// Copyright 2026 Timothy Place
//
//   PROBE_TONE     1 for catenae::tone<float, 1>, 0 for the sketch's oscillator
//   PROBE_RUNTIME  1 where the design is made at run time
//
// double_probe.sh builds the four images for the M4F and lists each one's double routines.

#include <array>

#include "catenae/tone.h"
#include "oscillator_sketch.h"

volatile double g_cycles = 0.01;
volatile float  g_last   = 0.0f;

extern "C" int probe_main() {
    std::array<float, 64> out{};
#if PROBE_TONE
    using generator = catenae::tone<float, 1>;
#if PROBE_RUNTIME
    generator g{0.25, 0.5f};
    g.set_design(catenae::tone_design<float>{g_cycles, 0.5f, 0.0});
#else
    constexpr generator g{0.01, 0.5f};
#endif
#else
    using generator = sketch::oscillator<float, 1>;
    constexpr sketch::oscillator_design<float> fixed{sketch::oscillator_shape::saw, 0.01, 0.5f, 0.0, 0.5};
#if PROBE_RUNTIME
    generator                        g{fixed};
    sketch::oscillator_design<float> d = fixed;
    d.frequency                        = g_cycles;
    g.set_design(d);
#else
    constexpr generator g{fixed};
#endif
#endif
    generator::state st{};
    g.reset(st);
    g.generate(st, catenae::span<float>(out));
    g_last = out[63];
    return 0;
}
