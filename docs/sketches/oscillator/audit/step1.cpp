/// @file step1.cpp
/// The audit's check of the bound in a restarted frame's first part (the design's 4.4 and 4.6):
/// an oscillator that stands exactly on an edge, runs backwards and is restarted. The move before
/// the restart is the increment less the part after it, which is rounded toward zero, so the move
/// is up to a word long, and the edge it passes is given a fraction of a frame past 1. Through the
/// skeleton's own interface, then a search. Built against the skeleton as it was audited, and
/// against a copy whose fraction is held to 1 (audit_checks.py makes it). Throwaway.
//
// Copyright 2026 Timothy Place

#define SKETCH_RECORD_PEAK 1

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "oscillator_sketch.h"

namespace {

using sketch::control;
using sketch::shape;

constexpr double k_cycle = 4294967296.0;

/// What a run leaves: the restarted frame's sample and the next, and the largest before the clamp.
struct seen {
    double restarted, next, largest;
};

/// A saw of `words` a frame backwards that reaches phase 0 as frame `frames` begins and is
/// restarted in it, a fraction `dm` of the frame before its end.
template <typename S>
seen on_an_edge(std::uint32_t words, int frames, double dm) {
    using synced = sketch::oscillator<S, 1, control::sync>;
    sketch::oscillator_design<S> d;
    d.form      = shape::saw;
    d.frequency = -static_cast<double>(words) / k_cycle;
    d.amplitude = S(1);
    d.phase     = static_cast<double>(static_cast<std::uint32_t>(words * static_cast<std::uint32_t>(frames))) / k_cycle;
    const synced           osc{d};
    typename synced::state st{};
    const auto             at = static_cast<std::size_t>(frames);
    std::vector<S>         out(at + 2), sync(out.size(), static_cast<S>(-(1.0 - dm) * 0.5));
    sync[at]     = static_cast<S>(dm * 0.5);
    sync[at + 1] = S(0.75);
    osc.reset(st);
    sketch::detail::g_peak = 0.0;
    osc.generate(st, catenae::span<S>(out.data(), out.size()), catenae::span<const S>(sync.data(), sync.size()));
    return {static_cast<double>(out[at]), static_cast<double>(out[at + 1]), sketch::detail::g_peak};
}

/// A saw under both controls that reaches phase 0 forwards as frame 1 begins, then runs backwards
/// at the same `words` a frame and is restarted in that frame.
template <typename S>
seen reverses(std::uint32_t words, double dm) {
    using both = sketch::oscillator<S, 1, control::frequency | control::sync>;
    sketch::oscillator_design<S> d;
    d.form      = shape::saw;
    d.frequency = static_cast<double>(words) / k_cycle;
    d.amplitude = S(1);
    d.phase     = 1.0 - static_cast<double>(words) / k_cycle;
    const both           osc{d};
    typename both::state st{};
    const S              c = static_cast<S>(static_cast<double>(words) / 2147483648.0);
    S                    out[3];
    const S              frequency[3] = {c, -c, -c};
    const S              sync[3]      = {static_cast<S>(-(1.0 - dm) * 0.5), static_cast<S>(dm * 0.5), S(0.75)};
    osc.reset(st);
    sketch::detail::g_peak = 0.0;
    osc.generate(st, catenae::span<S>(out, 3), catenae::span<const S>(frequency, 3), catenae::span<const S>(sync, 3));
    return {static_cast<double>(out[1]), static_cast<double>(out[2]), sketch::detail::g_peak};
}

std::uint64_t g_seed = 0x2545F4914F6CDD1Du;

double uniform() noexcept {
    g_seed ^= g_seed << 13;
    g_seed ^= g_seed >> 7;
    g_seed ^= g_seed << 17;
    return static_cast<double>(g_seed >> 11) / 9007199254740992.0;
}

/// Designs whose phase lands on an edge every few frames, under a sync source that restarts them
/// at any fraction: the largest sample before the clamp, over the amplitude.
template <typename S>
double search(shape form, int designs, bool small) {
    using synced = sketch::oscillator<S, 1, control::sync>;
    double worst = 0.0;
    for (int i = 0; i < designs; ++i) {
        const int           period = 1 + static_cast<int>(uniform() * 6.0); // frames from an edge to an edge
        const std::uint32_t words  = small ? 1u + static_cast<std::uint32_t>(uniform() * 6.0)
                                           : static_cast<std::uint32_t>(k_cycle / period) >> static_cast<int>(uniform() * 12.0);
        sketch::oscillator_design<S> d;
        d.form      = form;
        d.frequency = (uniform() < 0.75 ? -1.0 : 1.0) * static_cast<double>(words) / k_cycle;
        d.amplitude = S(1);
        d.width     = 0.5;
        d.phase     = static_cast<double>(static_cast<std::uint32_t>(words * static_cast<std::uint32_t>(1 + static_cast<int>(uniform() * 4.0)))) / k_cycle;
        const synced           osc{d};
        typename synced::state st{};
        S                      out[64], sync[64];
        double                 m = -0.5;
        for (int n = 0; n < 64; ++n) { // a source that rises through 0 every few frames, anywhere in the frame
            const double step = uniform() < 0.4 ? uniform() : 0.0;
            m += step;
            if (m >= 1.0) {
                m -= 2.0;
            }
            sync[n] = static_cast<S>(m);
        }
        osc.reset(st);
        sketch::detail::g_peak = 0.0;
        osc.generate(st, catenae::span<S>(out, 64), catenae::span<const S>(sync, 64));
        worst = sketch::detail::g_peak > worst ? sketch::detail::g_peak : worst;
    }
    return worst;
}

} // namespace

int main() {
    std::printf("a saw one word a frame backwards, on an edge, restarted dm of a frame before the frame's end:\n");
    std::printf("  the definition at dm = 0.25: the restarted frame's sample -0.0625, the next -0.4375\n");
    std::printf("  %-6s %-8s %-16s %-16s %s\n", "dm", "", "restarted frame", "the next", "largest before the clamp, over the amplitude");
    for (const double dm : {0.25, 0.6, 0.95}) {
        const seen a = on_an_edge<double>(1u, 1, dm), b = on_an_edge<float>(1u, 1, dm);
        std::printf("  %-6.2f %-8s %+-16.9f %+-16.9f %.9f\n", dm, "double", a.restarted, a.next, a.largest);
        std::printf("  %-6.2f %-8s %+-16.9f %+-16.9f %.9f\n", dm, "float", b.restarted, b.next, b.largest);
    }
    std::printf("a saw under both controls that reaches an edge forwards, reverses and is restarted, the largest less 1:\n");
    for (const std::uint32_t words : {1u << 30, 1u << 24, 1u << 16}) {
        for (const double dm : {0.3, 0.6}) {
            std::printf("  %10u words a frame, dm %.1f: double %+.3e  float %+.3e\n", words, dm, reverses<double>(words, dm).largest - 1.0,
                        reverses<float>(words, dm).largest - 1.0);
        }
    }
    std::printf("a search, 200000 designs a row, the largest less 1:\n");
    const struct {
        const char* what;
        shape       form;
    } forms[] = {{"saw", shape::saw}, {"pulse", shape::pulse}, {"triangle", shape::triangle}};
    for (const auto& form : forms) {
        std::printf("  %-10s increments of a few words: double %+.3e  float %+.3e;  ordinary: double %+.3e  float %+.3e\n", form.what,
                    search<double>(form.form, 200000, true) - 1.0, search<float>(form.form, 200000, true) - 1.0,
                    search<double>(form.form, 200000, false) - 1.0, search<float>(form.form, 200000, false) - 1.0);
    }
    return 0;
}
