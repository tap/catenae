/// @file oscillator_retuned.cpp
/// @brief A link-gate fixture: a float oscillator whose design is made at run time, which links
/// the software double that realises its frequency where double is software.
//
// Copyright 2026 Timothy Place
//
// A design's members are double, realised by a constexpr constructor: a constant design costs
// nothing (catenae_probe_oscillator), and one made at run time pays for the double arithmetic
// that takes its frequency to a word, as tone's does. The gate, run with --expect-refusal on the
// legs where double is software (the M4, the M4F, the M33), shows that it is there.

#include <array>

#include "catenae/oscillator.h"

namespace {

    volatile double g_frequency = 440.0 / 48000.0;

    std::array<float, 64> g_out{};

} // namespace


int main() {
    const catenae::oscillator<float, 1>  osc(catenae::oscillator_design<float>{}.with_frequency(g_frequency));
    catenae::oscillator<float, 1>::state st{};
    osc.reset(st);
    osc.generate(st, catenae::span<float>(g_out));
    return g_out[63] > 2.0f ? 1 : 0;
}
