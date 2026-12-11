/// @file held_rest.cpp
/// The audit's check of the held form from a reset (docs/audits/2026-12-10-oscillator-design.md):
/// the skeleton's generate_held after a reset against its generate given the control's rest value
/// on every frame, which CAT-STAGE-021 has as the same bits. The rest value is the design's
/// frequency as the control carries it, 2 f in S. Throwaway.
//
// Copyright 2026 Timothy Place

#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "oscillator_sketch.h"

namespace {

using sketch::control;
using sketch::shape;

template <typename S>
std::uint64_t bits_of(S x) {
    std::uint64_t u = 0;
    std::memcpy(&u, &x, sizeof(S));
    return u;
}

template <typename S>
void one(const char* format, double f, shape form) {
    constexpr std::size_t          frames = 256;
    sketch::oscillator_design<S>   d;
    d.form      = form;
    d.frequency = f;
    d.amplitude = S(1);
    const sketch::oscillator<S, 1, control::frequency> osc{d};
    typename sketch::oscillator<S, 1, control::frequency>::state held{}, run{};
    osc.reset(held);
    osc.reset(run);
    std::vector<S> a(frames), b(frames), c(frames, static_cast<S>(2.0 * f));
    osc.generate_held(held, catenae::span<S>(a.data(), a.size()));
    osc.generate(run, catenae::span<S>(b.data(), b.size()), catenae::span<const S>(c.data(), c.size()));
    std::size_t differ = 0;
    for (std::size_t n = 0; n < frames; ++n) {
        differ += bits_of(a[n]) != bits_of(b[n]) ? 1u : 0u;
    }
    std::printf("  %-6s f = %-22.17g design's increment %11" PRId32 "  control's %11" PRId32 "  frames that differ %3zu of %zu\n", format, f,
                sketch::detail::increment_of_design(f), sketch::detail::increment_of(static_cast<S>(2.0 * f)), differ, frames);
}

} // namespace

int main() {
    const double fs[] = {0.01, 440.0 / 48000.0, 1.0 / 3.0, 0.125, 0.25, 1000.0 / 44100.0};
    for (const shape form : {shape::saw, shape::sine}) {
        std::printf("%s, held from a reset against generate at the rest value:\n", form == shape::saw ? "saw" : "sine");
        for (const double f : fs) {
            one<double>("double", f, form);
            one<float>("float", f, form);
        }
    }
    // How many of the designs a host would write are exact as a control: f = hz / rate.
    std::size_t same_double = 0, same_float = 0, all = 0;
    for (const double rate : {44100.0, 48000.0, 96000.0}) {
        for (int hz = 20; hz <= 20000; hz += 1) {
            const double f = hz / rate;
            ++all;
            same_double += sketch::detail::increment_of_design(f) == sketch::detail::increment_of(2.0 * f) ? 1u : 0u;
            same_float += sketch::detail::increment_of_design(f) == sketch::detail::increment_of(static_cast<float>(2.0 * f)) ? 1u : 0u;
        }
    }
    std::printf("whole hertz from 20 to 20000 at 44.1, 48 and 96 kHz: %zu designs; the control's increment is the design's at %zu in double and %zu in float\n",
                all, same_double, same_float);
    return 0;
}
