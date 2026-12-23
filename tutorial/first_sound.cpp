/// @file first_sound.cpp
/// @brief Getting started, step 1: a saw through a resonant low-pass, four seconds of it, written
/// to first_sound.wav.
//
// Copyright 2026 Timothy Place

// ANCHOR: all
#include <cstdio>
#include <vector>

#include <catenae/catenae.h>

#include "flush_to_zero.h"
#include "wav.h"

int main() {
    const double rate = 48000.0;

    // A low-pass at 700 Hz, resonant. The spec's other members keep their defaults.
    const auto lowpass = catenae::svf<float, 2, 1>::from_spec(
        catenae::svf_spec<float>{}.with_frequency(catenae::cycles_per_sample(700.0f, rate)).with_q(4.0f));
    if (!lowpass) {
        std::puts(catenae::status_words(lowpass.error()));
        return 1;
    }

    // A saw at 55 Hz, a quarter of full scale, into the low-pass, in stereo.
    auto synth = catenae::emit{catenae::oscillator<float, 2>{catenae::cycles_per_sample(55.0, rate), 0.25f}} | *lowpass;

    catenae::memory_of<decltype(synth)> memory{};
    synth.reset(memory.state);

    // Once on the thread that runs the chain: tiny results become zero, as catenae's build expects.
    flush_subnormals_on_this_thread();

    std::vector<float> sound(4 * 48000 * 2);
    const std::size_t  written = synth.process(memory, sound, sound);

    return written == 4 * 48000 && write_wav("first_sound.wav", sound, 48000, 2) ? 0 : 1;
}


// ANCHOR_END: all
