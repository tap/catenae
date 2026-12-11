/// @file lfo_sweep.h
/// @brief A filter an LFO sweeps: a resonant low-pass on a stereo bus whose cutoff is a control,
/// its design over the range the sweep covers as a table, and the chain that makes the control
/// from a tone (guide: A filter an LFO sweeps).
//
// Copyright 2026 Timothy Place
//
// The design was printed in hexadecimal, so that every bit is written, by from_spec() on the hosted
// Linux leg's build (GCC 13, glibc's tanf), from the spec and the range beside it; the battery
// checks it against from_spec() on every leg (test_svf_control.cpp, TheLfoTableIsWhatMakeGives).
// Nothing here runs a designer: an image of this table links no software double.

#ifndef CATENAE_EXAMPLES_LFO_SWEEP_H
#define CATENAE_EXAMPLES_LFO_SWEEP_H


#include "catenae/emit.h"
#include "catenae/gain.h"
#include "catenae/octaves_to_frequency.h"
#include "catenae/offset.h"
#include "catenae/svf.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/tone.h"

namespace example {

    // ANCHOR: filter
    /// The filter: one section of the state-variable filter on a stereo bus at 48 kHz, its
    /// corner a control, a fraction of Nyquist every frame.
    using lfo_filter_t = catenae::svf<float, 2, 1, catenae::svf_control::frequency>;
    using lfo_design_t = lfo_filter_t::design_type;

    /// What its design is made from: a low-pass at Q 4, +12 dB at its corner, resting at 1 kHz
    /// before any control.
    inline constexpr catenae::svf_spec<float> lfo_spec = catenae::svf_spec<float>{}
                                                             .with_response(catenae::svf_response::lowpass)
                                                             .with_frequency(1000.0f / 48000.0f)
                                                             .with_q(4.0f)
                                                             .with_ramp_frames(64);

    /// The corners a control reaches: 100 Hz to 8 kHz, written as the spec is, in cycles per
    /// sample. The control itself is a fraction of Nyquist, and a control outside is the nearest.
    inline constexpr catenae::svf_control_range<float> lfo_range = catenae::svf_control_range<float>{}
                                                                       .with_lowest_frequency(100.0f / 48000.0f)
                                                                       .with_highest_frequency(8000.0f / 48000.0f);

    /// from_spec(lfo_spec, lfo_range): its tail is the longest over the range, at 100 Hz.
    inline constexpr auto lfo_design = lfo_design_t::from_table(
        lfo_design_t::inner_type::from_table({{{0x1.0c774ep-4f, 0x1p-2f, 0x0p+0f, 0x0p+0f, 0x1p+0f}}},
                                             {0x1.e839c4p+0f, 0x1.db10e4p+5f, 10437, 879, 0x1.4c863cp-116f}, 64),
        0x1.111112p-8f, 0x1.555556p-2f, 0x1.555556p-5f, 0x1p+0f,
        {0x1.e839c4p+0f, 0x1.30a1f2p+9f, 102681, 8743, 0x1.7892ap-113f});

    /// The filter, a constant: a static strip of it is built by constant initialisation.
    inline constexpr lfo_filter_t lfo_filter{lfo_design};
    // ANCHOR_END: filter

    // ANCHOR: lfo
    /// The LFO: a tone of half a hertz, two octaves each way about 1 kHz, as a fraction of
    /// Nyquist. The gain is 2 with no ramp (its 0 frames); log2(1000 / 24000) is -4.585 octaves.
    inline constexpr auto lfo = catenae::emit{catenae::tone<float, 1>{0.5 / 48000.0, 1.0f}}
                                | catenae::gain<float, 1>{2.0f, 0} | catenae::offset<float, 1>{-4.5849625f}
                                | catenae::octaves_to_frequency<float>{};
    // ANCHOR_END: lfo

} // namespace example

#endif // CATENAE_EXAMPLES_LFO_SWEEP_H
