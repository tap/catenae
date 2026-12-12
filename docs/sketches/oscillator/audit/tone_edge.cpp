/// @file tone_edge.cpp
/// The audit's check of "the free oscillator of a sine is `tone` bit for bit" at and past the
/// edges of the design's range: the skeleton's sine against catenae::tone of the same design.
/// Throwaway.
//
// Copyright 2026 Timothy Place

#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "catenae/tone.h"
#include "oscillator_sketch.h"

namespace {

template <typename S>
std::uint64_t bits_of(S x) {
    std::uint64_t u = 0;
    std::memcpy(&u, &x, sizeof(S));
    return u;
}

template <typename S>
std::size_t differ(double f) {
    constexpr std::size_t        frames = 4096;
    sketch::oscillator_design<S> d;
    d.form      = sketch::shape::sine;
    d.frequency = f;
    d.amplitude = S(0.5);
    const sketch::oscillator<S, 1> osc{d};
    typename sketch::oscillator<S, 1>::state os{};
    osc.reset(os);
    const catenae::tone<S, 1> ref{catenae::tone_design<S>{f, S(0.5), 0.0}};
    typename catenae::tone<S, 1>::state ts{};
    ref.reset(ts);
    std::vector<S> a(frames), b(frames);
    osc.generate(os, catenae::span<S>(a.data(), a.size()));
    ref.generate(ts, catenae::span<S>(b.data(), b.size()));
    std::size_t count = 0;
    for (std::size_t n = 0; n < frames; ++n) {
        count += bits_of(a[n]) != bits_of(b[n]) ? 1u : 0u;
    }
    return count;
}

} // namespace

int main() {
    const double inf  = std::numeric_limits<double>::infinity();
    const double tie  = -1.0 / 8589934592.0; // -2^-33: half a word below 0
    const double tie2 = 1.5 / 4294967296.0;  // a word and a half above 0
    const double fs[] = {0.01, 0.25, 0.49999, -0.25, -0.5, 0.5, 0.75, 1.25, inf, -inf, tie, -3.0 * tie, tie2, -tie2};
    std::printf("the skeleton's free sine against tone, frames of 4096 whose bits differ:\n");
    for (const double f : fs) {
        std::printf("  f = %-24.17g skeleton's increment %11" PRId32 "  tone's word %10" PRIu32 "  double %4zu  float %4zu\n", f,
                    sketch::detail::increment_of_design(f), catenae::detail::tone_phase(f), differ<double>(f), differ<float>(f));
    }
    return 0;
}
