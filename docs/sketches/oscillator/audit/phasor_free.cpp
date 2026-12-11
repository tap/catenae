/// @file phasor_free.cpp
/// The audit's check of 4.6's "exact to the sample in time": the skeleton's synced oscillator fed
/// by a phasor of its own design against itself running free, a frequency at a time, at the four
/// host_check runs and at frequencies a host would write. Throwaway.
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "oscillator_sketch.h"

namespace {

using sketch::control;
using sketch::shape;

template <typename S>
double differs(shape form, double frequency) {
    sketch::oscillator_design<S> d;
    d.form      = form;
    d.frequency = frequency;
    d.width     = 0.3;
    const sketch::oscillator<S, 1, control::none>           free(d);
    const sketch::oscillator<S, 1, control::sync>           synced(d);
    const sketch::phasor<S>                                 source(frequency);
    typename sketch::oscillator<S, 1, control::none>::state a{};
    typename sketch::oscillator<S, 1, control::sync>::state b{};
    typename sketch::phasor<S>::state                       p{};
    free.reset(a);
    synced.reset(b);
    source.reset(p);
    std::vector<S> x(8192), y(8192), m(8192);
    source.generate(p, catenae::span<S>(m));
    free.generate(a, catenae::span<S>(x));
    synced.generate(b, catenae::span<S>(y), catenae::span<const S>(m));
    double worst = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        worst = std::fmax(worst, std::fabs(static_cast<double>(x[i]) - static_cast<double>(y[i])));
    }
    return worst;
}

} // namespace

int main() {
    const struct {
        const char* what;
        double      frequency;
    } rows[] = {{"host_check's 0.009033203125", 0.009033203125}, {"host_check's 0.0146728515625", 0.0146728515625},
                {"host_check's 0.1", 0.1},                       {"host_check's 0.37", 0.37},
                {"55 Hz of 48 kHz", 55.0 / 48000.0},             {"110 Hz of 48 kHz", 110.0 / 48000.0},
                {"440 Hz of 48 kHz", 440.0 / 48000.0},           {"1000 Hz of 44.1 kHz", 1000.0 / 44100.0},
                {"5000 Hz of 48 kHz", 5000.0 / 48000.0}};
    std::printf("synced to a phasor of its own design against itself free, the largest difference over 8192 frames:\n");
    std::printf("  %-30s %-10s %-10s %-10s %-10s   %-10s %-10s %-10s %-10s  2 / increment\n", "", "saw", "pulse", "triangle", "sine", "saw f32",
                "pulse f32", "tri f32", "sine f32");
    for (const auto& row : rows) {
        std::printf("  %-30s", row.what);
        for (const shape form : {shape::saw, shape::pulse, shape::triangle, shape::sine}) {
            std::printf(" %-10.2e", differs<double>(form, row.frequency));
        }
        std::printf("  ");
        for (const shape form : {shape::saw, shape::pulse, shape::triangle, shape::sine}) {
            std::printf(" %-10.2e", differs<float>(form, row.frequency));
        }
        std::printf("  %.2e\n", 2.0 / std::fabs(static_cast<double>(sketch::detail::increment_of_design(row.frequency))));
    }
    return 0;
}
