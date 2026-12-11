/// @file test_signals.h
/// @brief Generators in a chain: pink noise at the head of a stereo source, a pilot tone added
/// under a programme, a click through a delay, and a tone onto a 16-bit path (guide: Test signals).
//
// Copyright 2026 Timothy Place
//
// Each chain is a constant made with no designer: the source's pink noise is at its default
// design, 0.1 RMS at a crest factor of 12 dB, until test_signals.cpp asks from_spec() for another.

#ifndef CATENAE_EXAMPLES_TEST_SIGNALS_H
#define CATENAE_EXAMPLES_TEST_SIGNALS_H


#include "catenae/catenae.h"

namespace example {

    // ANCHOR: source
    /// A stereo noise source: pink noise at the head of a chain, then a level that ramps. The
    /// emit's input is only its clock, and every stage is in place, so the chain runs over the
    /// buffer it fills.
    struct noise; // what the chain finds the generator's stage by

    inline constexpr auto noise_source =
        catenae::name<noise>(catenae::emit{catenae::pink_noise<float, 2>{}}) | catenae::gain<float, 2>{1.0f, 96};
    using noise_source_t = decltype(noise_source);
    // ANCHOR_END: source

    // ANCHOR: pilot
    /// A pilot tone under a programme: 1 kHz at 48 kHz, 60 dB below full scale, added to whatever
    /// passes through.
    inline constexpr auto with_pilot =
        catenae::gain<float, 2>{0.5f, 0} | catenae::overlay{catenae::tone<float, 2>{1000.0 / 48000.0, 0.001f}};
    using with_pilot_t = decltype(with_pilot);
    // ANCHOR_END: pilot

    // ANCHOR: click
    /// A click through a chain reads its latency: one impulse, then the chain under test.
    inline constexpr auto clicked = catenae::emit{catenae::impulse_train<float, 2>{}} | catenae::delay<float, 2, 32>{};
    using clicked_t               = decltype(clicked);
    static_assert(clicked_t::exact_latency == catenae::ratio{32, 1}, "what the click should find");
    // ANCHOR_END: click

    // ANCHOR: sixteen
    /// A full-scale tone onto a 16-bit path. The chain is not in place (float in, q15 out), so it
    /// is given a buffer of floats as its clock; what they hold is never read.
    inline constexpr auto to_sixteen =
        catenae::emit{catenae::tone<float, 1>{1.0 / 64.0, 1.0f}} | catenae::convert<float, catenae::q15, 1>{};
    using to_sixteen_t = decltype(to_sixteen);
    // ANCHOR_END: sixteen

} // namespace example

#endif // CATENAE_EXAMPLES_TEST_SIGNALS_H
