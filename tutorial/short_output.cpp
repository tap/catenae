/// @file short_output.cpp
/// @brief Getting started's handler at work: step 1's saw into a gain, given an output too small
/// for its input, which is check 2. It belongs to no page; catenae's battery runs it and reads what the
/// handler prints.
//
// Copyright 2026 Timothy Place

#include <cstddef>
#include <vector>

#include <catenae/catenae.h>

int main() {
    auto synth = catenae::emit{catenae::oscillator<float, 2>{catenae::cycles_per_sample(55.0, 48000.0), 0.25f}}
                 | catenae::gain<float, 2>{0.5f, 0u};

    catenae::memory_of<decltype(synth)> memory{};
    synth.reset(memory.state);

    // 64 frames in, and room for 32 out.
    std::vector<float> in(64 * 2);
    std::vector<float> out(32 * 2);
    const std::size_t  written = synth.process(memory, in, out);

    // Not reached: the handler has stopped the program.
    return written == 0 ? 0 : 1;
}
