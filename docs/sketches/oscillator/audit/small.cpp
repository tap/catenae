/// @file small.cpp
/// The audit's checks of what a reviewer found in the skeleton by trying it against its words:
/// an oscillator at a reset under a frequency control of 0, then backwards and restarted; a run
/// divided into calls; a sync source a hair below 0; a negative amplitude; and what a straight
/// shape leaves in the state of a type without sync when its design becomes a sine. Throwaway.
//
// Copyright 2026 Timothy Place

#define SKETCH_RECORD_PEAK 1

#include <cmath>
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

std::uint64_t g_seed = 0xD1B54A32D192ED03u;

double uniform() noexcept {
    g_seed ^= g_seed << 13;
    g_seed ^= g_seed >> 7;
    g_seed ^= g_seed << 17;
    return static_cast<double>(g_seed >> 11) / 9007199254740992.0;
}

/// The default design, a frequency control of 0 and then of one word backwards, a restart in that frame.
template <typename S>
void at_rest_then_back(const char* name) {
    using both = sketch::oscillator<S, 1, control::frequency | control::sync>;
    const both           osc{sketch::oscillator_design<S>{}};
    typename both::state st{};
    const S              word         = static_cast<S>(-1.0 / 2147483648.0);
    const S              frequency[4] = {S(0), word, word, word};
    const S              sync[4]      = {S(-0.001), S(0.9), S(0.95), S(0.97)};
    S                    out[4];
    osc.reset(st);
    sketch::detail::g_peak = 0.0;
    osc.generate(st, catenae::span<S>(out, 4), catenae::span<const S>(frequency, 4), catenae::span<const S>(sync, 4));
    std::printf("  %-6s written %+.6f %+.6f %+.6f %+.6f; the largest before the clamp %.6f of the amplitude\n", name, static_cast<double>(out[0]),
                static_cast<double>(out[1]), static_cast<double>(out[2]), static_cast<double>(out[3]), sketch::detail::g_peak);
}

/// A synced shape in one call against a frame a call: frames whose bits differ, and how many by more than a zero's sign.
template <typename S>
void division(const char* name, shape form, int trials) {
    using synced = sketch::oscillator<S, 1, control::sync>;
    std::size_t differ = 0, more = 0, states = 0;
    for (int t = 0; t < trials; ++t) {
        sketch::oscillator_design<S> d;
        d.form      = form;
        d.frequency = uniform() - 0.5;
        d.phase     = uniform() < 0.5 ? 0.0 : uniform();
        d.width     = 0.3;
        const synced           osc{d};
        typename synced::state a{}, b{};
        S                      x[48], y[48], sync[48];
        double                 m = -0.5;
        for (int n = 0; n < 48; ++n) {
            m += uniform() < 0.5 ? uniform() * 0.9 : 0.0;
            m -= m >= 1.0 ? 2.0 : 0.0;
            sync[n] = static_cast<S>(m);
        }
        osc.reset(a);
        osc.reset(b);
        osc.generate(a, catenae::span<S>(x, 48), catenae::span<const S>(sync, 48));
        for (std::size_t n = 0; n < 48; ++n) {
            osc.generate(b, catenae::span<S>(y + n, 1), catenae::span<const S>(sync + n, 1));
        }
        for (int n = 0; n < 48; ++n) {
            if (bits_of(x[n]) != bits_of(y[n])) {
                ++differ;
                more += x[n] != y[n] ? 1u : 0u;
            }
        }
        states += std::memcmp(&a, &b, sizeof a) != 0 ? 1u : 0u;
    }
    std::printf("  %-6s %-8s %d runs of 48 frames: frames whose bits differ %zu, by more than the sign of a zero %zu, states left that differ %zu\n",
                name, form == shape::sine ? "sine" : (form == shape::saw ? "saw" : (form == shape::pulse ? "pulse" : "triangle")), trials, differ,
                more, states);
}

/// A sine that stands still and is restarted to where it stands: the restart leaves a zero for
/// the next frame, which one call adds and a call that begins there does not.
template <typename S>
void division_of_a_zero(const char* name) {
    using synced = sketch::oscillator<S, 1, control::sync>;
    for (const double amplitude : {1.0, -1.0}) {
        for (const double phase : {0.0, 0.5}) {
            sketch::oscillator_design<S> d;
            d.form      = shape::sine;
            d.frequency = 0.0;
            d.amplitude = static_cast<S>(amplitude);
            d.phase     = phase;
            const synced           osc{d};
            typename synced::state a{}, b{};
            const S                sync[4] = {S(-0.5), S(0.25), S(0.5), S(0.75)};
            S                      x[4], y[4];
            osc.reset(a);
            osc.reset(b);
            osc.generate(a, catenae::span<S>(x, 4), catenae::span<const S>(sync, 4));
            for (std::size_t n = 0; n < 4; ++n) {
                osc.generate(b, catenae::span<S>(y + n, 1), catenae::span<const S>(sync + n, 1));
            }
            std::printf("  %-6s amplitude %+.0f, phase %.1f: one call writes", name, amplitude, phase);
            for (const S v : x) {
                std::printf(" %s0", std::signbit(v) ? "-" : "+");
            }
            std::printf(", a frame a call");
            for (const S v : y) {
                std::printf(" %s0", std::signbit(v) ? "-" : "+");
            }
            std::printf("%s\n", std::memcmp(x, y, sizeof x) == 0 ? "" : "   <- the bits differ");
        }
    }
}

/// A sync source that is below 0 by less than a word, then above: whether the oscillator restarts.
template <typename S>
void hair_below(const char* name) {
    using synced = sketch::oscillator<S, 1, control::sync>;
    sketch::oscillator_design<S> d;
    d.frequency = 0.01;
    const synced        osc{d};
    const std::uint32_t inc = static_cast<std::uint32_t>(sketch::detail::increment_of_design(0.01));
    for (const double before : {-1.0e-9, -4.0e-10}) {
        typename synced::state st{};
        osc.reset(st);
        const S sync[2] = {static_cast<S>(before), S(0.25)};
        S       out[2];
        osc.generate(st, catenae::span<S>(out, 2), catenae::span<const S>(sync, 2));
        std::printf("  %-6s from a reset, the source at %.0e and then 0.25: the first is the word %d, and the oscillator %s\n", name, before,
                    static_cast<int>(sketch::detail::phase_of(static_cast<S>(before))), st.phase == 2u * inc ? "is not restarted" : "is restarted");
    }
}

/// A saw at 0.1 of the rate with a positive and with a negative amplitude.
void negative_amplitude() {
    for (const float amplitude : {0.5f, -0.5f}) {
        sketch::oscillator_design<float> d;
        d.frequency = 0.1;
        d.amplitude = amplitude;
        const sketch::oscillator<float, 1> osc{d};
        sketch::oscillator<float, 1>::state st{};
        float                               out[12];
        osc.reset(st);
        osc.generate(st, catenae::span<float>(out, 12));
        std::printf("  amplitude %+.1f:", static_cast<double>(amplitude));
        for (const float v : out) {
            std::printf(" %+.4f", static_cast<double>(v));
        }
        std::printf("\n");
    }
}

/// A free saw whose last frame passed its edge, then a sine by set_design, then a saw again.
void carry_outlives() {
    sketch::oscillator_design<float> saw;
    saw.frequency = 0.25;
    saw.amplitude = 0.5f;
    saw.phase     = 0.125;
    sketch::oscillator<float, 1>        osc{saw};
    sketch::oscillator<float, 1>::state st{};
    std::vector<float>                  out(100000);
    osc.reset(st);
    osc.generate(st, catenae::span<float>(out.data(), 4)); // the fourth frame passes the edge
    const float left = st.carry;
    sketch::oscillator_design<float> sine = saw;
    sine.form = shape::sine;
    osc.set_design(sine);
    osc.generate(st, catenae::span<float>(out.data(), out.size()));
    std::printf("  the saw leaves %+.6f for its next frame; after %zu frames of a sine the state still holds %+.6f\n", static_cast<double>(left),
                out.size(), static_cast<double>(st.carry));
}

} // namespace

int main() {
    std::printf("the default design under a frequency control of 0 and then one word backwards, restarted in that frame:\n");
    at_rest_then_back<double>("double");
    at_rest_then_back<float>("float");
    std::printf("a synced shape in one call against a frame a call, at random:\n");
    for (const shape form : {shape::saw, shape::pulse, shape::triangle, shape::sine}) {
        division<double>("double", form, 200000);
        division<float>("float", form, 200000);
    }
    std::printf("a sine at a frequency of 0, restarted in its second frame (every sample is a zero):\n");
    division_of_a_zero<double>("double");
    division_of_a_zero<float>("float");
    std::printf("a sync source a hair below 0 (the design: a cycle began if m' < 0 <= m):\n");
    hair_below<double>("double");
    hair_below<float>("float");
    std::printf("a saw of amplitude 0.5 and of -0.5:\n");
    negative_amplitude();
    std::printf("a type without sync, a saw and then a sine by set_design:\n");
    carry_outlives();
    return 0;
}
