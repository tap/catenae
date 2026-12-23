/// @file bassline.cpp
/// @brief Getting started, step 2: a bassline. A tune sets the saw's pitch, and each note opens
/// the filter and lets it fall shut, while a slow sweep opens it further across the phrase.
/// Written to bassline.wav.
//
// Copyright 2026 Timothy Place

// ANCHOR: all
#include <cmath>
#include <cstdio>
#include <vector>

#include <catenae/catenae.h>

#include "flush_to_zero.h"
#include "wav.h"

// ANCHOR: types
using saw_t    = catenae::oscillator<float, 2, catenae::oscillator_control::frequency>;
using filter_t = catenae::svf<float, 2, 1, catenae::svf_control::frequency>;
// ANCHOR_END: types


int main() {
    const double rate = 48000.0;

    // ANCHOR: design
    // A low-pass at 400 Hz whose cutoff a control moves between 60 Hz and 6 kHz.
    const auto lowpass = filter_t::from_spec(
        catenae::svf_spec<float>{}.with_frequency(catenae::cycles_per_sample(400.0f, rate)).with_q(5.0f),
        catenae::svf_control_range<float>{}
            .with_lowest_frequency(catenae::cycles_per_sample(60.0f, rate))
            .with_highest_frequency(catenae::cycles_per_sample(6000.0f, rate)));
    if (!lowpass) {
        std::puts(catenae::status_words(lowpass.error()));
        return 1;
    }

    auto synth = catenae::emit{saw_t{catenae::oscillator_design<float>{}.with_amplitude(0.25f)}} | *lowpass;
    // ANCHOR_END: design

    catenae::memory_of<decltype(synth)> memory{};
    synth.reset(memory.state);
    flush_subnormals_on_this_thread();

    // ANCHOR: tune
    // Sixteen sixteenth-notes at 120 beats a minute, as MIDI note numbers, played four times.
    const int         tune[16] = {33, 33, 45, 33, 36, 33, 45, 48, 33, 33, 45, 33, 31, 31, 43, 38};
    const std::size_t step     = 48000 / 8;
    const std::size_t frames   = 4 * 16 * step;

    std::vector<float> pitch(frames);
    std::vector<float> cutoff(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        const int   note    = tune[(i / step) % 16];
        const float seconds = static_cast<float>(i % step) / 48000.0f; // into this note
        const float pluck   = std::exp(-seconds * 14.0f);              // 1 at the note's start, falling
        const float sweep   = 0.5f - 0.5f * std::cos(6.2831853f * static_cast<float>(i) / static_cast<float>(frames));

        pitch[i]  = catenae::fraction_of_nyquist(440.0f * std::exp2(static_cast<float>(note - 69) / 12.0f), rate);
        cutoff[i] = catenae::fraction_of_nyquist(120.0f + (400.0f + 4000.0f * sweep) * pluck, rate);
    }
    // ANCHOR_END: tune

    // ANCHOR: process
    std::vector<float> sound(frames * 2);
    const std::size_t  written =
        synth.process(memory, sound, sound, catenae::control<saw_t, catenae::unit::frequency>(pitch),
                      catenae::control<filter_t, catenae::unit::frequency>(cutoff));

    return written == frames && write_wav("bassline.wav", sound, 48000, 2) ? 0 : 1;
    // ANCHOR_END: process
}


// ANCHOR_END: all
