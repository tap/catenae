/// @file filter_sweep.h
/// @brief A filter whose cutoff moves: a resonant low-pass on a stereo bus, the spec its designs
/// are made from, and the two ends of its sweep as tables (guide: A filter that moves).
//
// Copyright 2026 Timothy Place
//
// The two designs were printed in hexadecimal, so that every bit is written, by from_spec() on the
// hosted Linux leg's build (GCC 13, glibc's tanf), from the spec beside them; the battery checks
// each against from_spec() on every leg (test_svf_design.cpp, TheSweepTablesAreWhatMakeGives). Nothing
// here runs a designer: an image of these tables links no software double.

#ifndef CATENAE_EXAMPLES_FILTER_SWEEP_H
#define CATENAE_EXAMPLES_FILTER_SWEEP_H


#include "catenae/svf.h"
#include "catenae/svf_design.h"

namespace example {

    // ANCHOR: filter
    /// The filter: one section of the state-variable filter on a stereo bus at 48 kHz.
    using sweep_filter_t = catenae::svf<float, 2>;
    using sweep_design_t = sweep_filter_t::design_type;

    /// What its designs are made from: a low-pass at Q 4, +12 dB at its corner, each design
    /// reached over 64 frames, one callback. A sweep changes the frequency and nothing else.
    inline constexpr catenae::svf_spec<float> sweep_spec = catenae::svf_spec<float>{}
                                                               .with_response(catenae::svf_response::lowpass)
                                                               .with_frequency(200.0f / 48000.0f)
                                                               .with_q(4.0f)
                                                               .with_ramp_frames(64);

    /// from_spec(sweep_spec), at 200 Hz: where the sweep starts.
    inline constexpr auto sweep_low =
        sweep_design_t::from_table({{{0x1.acf4e8p-7f, 0x1p-2f, 0x0p+0f, 0x0p+0f, 0x1p+0f}}},
                                   {0x1.318f5cp+3f, 0x1.28104cp+8f, 51555, 4373, 0x1.7c9d96p-114f}, 64);

    /// from_spec(sweep_spec.with_frequency(8000.0f / 48000.0f)): where it ends.
    inline constexpr auto sweep_high =
        sweep_design_t::from_table({{{0x1.279a76p-1f, 0x1p-2f, 0x0p+0f, 0x0p+0f, 0x1p+0f}}},
                                   {0x1.bb67acp-3f, 0x1.20acd6p+3f, 1584, 134, 0x1.8fac2ep-118f}, 64);

    /// The filter as it starts, a constant: a static chain of it is built by constant
    /// initialisation.
    inline constexpr sweep_filter_t sweep_filter{sweep_low};
    // ANCHOR_END: filter

} // namespace example

#endif // CATENAE_EXAMPLES_FILTER_SWEEP_H
