/// @file bassline.h
/// @brief Getting started, step 3: step 2's bassline made a callback at a time, its chain and its
/// memory at file scope beside the function that renders.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TUTORIAL_BASSLINE_H
#define CATENAE_TUTORIAL_BASSLINE_H

// ANCHOR: all
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include <catenae/catenae.h>

using saw_t    = catenae::oscillator<float, 2, catenae::oscillator_control::frequency>;
using filter_t = catenae::svf<float, 2, 1, catenae::svf_control::frequency>;


// ANCHOR: synth
// The synth of step 2. value() stops the program if the designer refused the spec.
inline auto make_synth() {
    const double rate    = 48000.0;
    const auto   lowpass = filter_t::from_spec(
        catenae::svf_spec<float>{}.with_frequency(catenae::cycles_per_sample(400.0f, rate)).with_q(5.0f),
        catenae::svf_control_range<float>{}
            .with_lowest_frequency(catenae::cycles_per_sample(60.0f, rate))
            .with_highest_frequency(catenae::cycles_per_sample(6000.0f, rate)));

    return catenae::emit{saw_t{catenae::oscillator_design<float>{}.with_amplitude(0.25f)}} | lowpass.value();
}


const auto                                 synth = make_synth();
static catenae::memory_of<decltype(synth)> memory{};
// ANCHOR_END: synth


// ANCHOR: render
// Writes the next `frames` stereo frames to `out`, carrying on where the last call stopped.
inline void render(float* out, std::size_t frames) {
    static const int         tune[16] = {33, 33, 45, 33, 36, 33, 45, 48, 33, 33, 45, 33, 31, 31, 43, 38};
    static const std::size_t step     = 48000 / 8;
    static const std::size_t song     = 4 * 16 * step;
    static std::size_t       position = 0; // frames since the song began

    static std::array<float, 512> pitch{};
    static std::array<float, 512> cutoff{};

    while (frames > 0) {
        const std::size_t n = std::min(frames, pitch.size());
        for (std::size_t i = 0; i < n; ++i, ++position) {
            const int   note    = tune[(position / step) % 16];
            const float seconds = static_cast<float>(position % step) / 48000.0f;
            const float pluck   = std::exp(-seconds * 14.0f);
            const float sweep =
                0.5f - 0.5f * std::cos(6.2831853f * static_cast<float>(position % song) / static_cast<float>(song));

            pitch[i] = catenae::fraction_of_nyquist(440.0f * std::exp2(static_cast<float>(note - 69) / 12.0f), 48000.0);
            cutoff[i] = catenae::fraction_of_nyquist(120.0f + (400.0f + 4000.0f * sweep) * pluck, 48000.0);
        }

        const catenae::span<float> sound{out, n * 2};
        const std::size_t          written = synth.process(
            memory, sound, sound,
            catenae::control<saw_t, catenae::unit::frequency>(catenae::span<const float>{pitch.data(), n}),
            catenae::control<filter_t, catenae::unit::frequency>(catenae::span<const float>{cutoff.data(), n}));
        out += written * 2;
        frames -= written;
    }
}


// ANCHOR_END: render
// ANCHOR_END: all

#endif // CATENAE_TUTORIAL_BASSLINE_H
