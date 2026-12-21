/// @file multitap_pattern.cpp
/// @brief The pattern of multitap_pattern.h at 48 kHz in callbacks of 64 frames: an impulse heard
/// at each tap's beat and place at 120 beats a minute and again at 90, the taps gliding between;
/// and a tap's pan moved across, by one ramp of the mix and by a host's steps along the
/// equal-power path (guide: Several reads of one line).
//
// Copyright 2026 Timothy Place

#include "multitap_pattern.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "catenae/compiler.h"
#include "catenae/span.h"

namespace {

    // ANCHOR: memory
    /// The taps' line, the caller's: two seconds at 48 kHz, the read's frames and a chunk's.
    constexpr std::size_t k_line_values =
        catenae::line_frames_for<catenae::delay_read::hermite>(96000u + 63u); // mono: one value a frame
    CATENAE_CONSTINIT std::array<float, k_line_values> s_line{};
    CATENAE_CONSTINIT catenae::memory_of<example::pattern_t> s_memory{};
    // ANCHOR_END: memory

    constexpr double k_rate = 48000.0;

    // ANCHOR: callback
    /// A callback of 64 frames: a mono input, a stereo output.
    void callback(const example::pattern_t& pattern, const std::array<float, 64>& in,
                  std::array<float, 64 * 2>& out) noexcept {
        pattern.process(s_memory, in, out);
    }

    /// What a host does between callbacks when its tempo moves: each tap glides to its new time.
    bool set_tempo(example::pattern_t& pattern, double bpm) noexcept {
        const auto design = example::pattern_design(k_rate, bpm);
        if (design) {
            catenae::apply_design<example::pattern_taps_t>(pattern, *design);
        }
        return static_cast<bool>(design);
    }

    /// What a host does when a tap's level or place moves: a new matrix, ramped over `ramp` frames.
    void set_pan(example::pattern_t& pattern, const std::array<float, 4>& gains, const std::array<float, 4>& pans,
                 std::uint32_t ramp) noexcept {
        const catenae::mix_design<float, 4, 2> design{example::pattern_matrix(gains, pans), ramp};
        catenae::apply_design<example::pattern_pan_t>(pattern, design);
    }
    // ANCHOR_END: callback

    /// Whether `a` and `b` are the same bits.
    bool same(float a, float b) noexcept {
        return std::memcmp(&a, &b, sizeof(float)) == 0;
    }

    /// An impulse at the first frame of `calls` callbacks: each frame out that is not silent, its
    /// frame and its two values, in order, at most four.
    struct arrival {
        std::size_t frame;
        float       left;
        float       right;
    };

    std::size_t impulse(const example::pattern_t& pattern, std::size_t calls, std::array<arrival, 4>& found) {
        std::array<float, 64>     in{};
        std::array<float, 64 * 2> out{};
        std::size_t               count = 0;
        for (std::size_t call = 0; call < calls; ++call) {
            in[0] = call == 0 ? 1.0f : 0.0f;
            callback(pattern, in, out);
            for (std::size_t f = 0; f < 64; ++f) {
                const bool heard = std::fpclassify(out[2 * f]) != FP_ZERO || std::fpclassify(out[2 * f + 1]) != FP_ZERO;
                if (heard && count < found.size()) {
                    found[count++] = {call * 64 + f, out[2 * f], out[2 * f + 1]};
                }
            }
        }
        return count;
    }

    /// `calls` callbacks of silence.
    void silence(const example::pattern_t& pattern, std::size_t calls) {
        const std::array<float, 64> in{};
        std::array<float, 64 * 2>   out{};
        for (std::size_t call = 0; call < calls; ++call) {
            callback(pattern, in, out);
        }
    }

    /// Whether each arrival is its tap's: at its time, its two values the matrix's column.
    bool arrivals_hold(const std::array<arrival, 4>& found, std::size_t count, double bpm) {
        const auto m  = example::pattern_matrix(example::pattern_gains, example::pattern_pans);
        bool       ok = count == 4;
        for (std::size_t t = 0; t < count; ++t) {
            const auto at = static_cast<std::size_t>(example::pattern_beats[t] * 60.0 / bpm * k_rate);
            std::printf("  tap %lu at frame %lu (its beat's %lu): left %+.4f, right %+.4f\n",
                        static_cast<unsigned long>(t), static_cast<unsigned long>(found[t].frame),
                        static_cast<unsigned long>(at), static_cast<double>(found[t].left),
                        static_cast<double>(found[t].right));
            ok = ok && found[t].frame == at && same(found[t].left, m[t]) && same(found[t].right, m[4 + t]);
        }
        return ok;
    }

    /// The least power of the left and right channels together, in dB, over `calls` callbacks of
    /// a constant input of 1, calling `between(call)` before each.
    template <typename Between>
    double least_power_db(const example::pattern_t& pattern, std::size_t calls, Between between) {
        const std::array<float, 64> in = [] {
            std::array<float, 64> a{};
            a.fill(1.0f);
            return a;
        }();
        std::array<float, 64 * 2> out{};
        double                    least = 1.0e9;
        for (std::size_t call = 0; call < calls; ++call) {
            between(call);
            callback(pattern, in, out);
            for (std::size_t f = 0; f < 64; ++f) {
                const double l = static_cast<double>(out[2 * f]);
                const double r = static_cast<double>(out[2 * f + 1]);
                least          = std::min(least, l * l + r * r);
            }
        }
        return 10.0 * std::log10(least);
    }

} // namespace


int main() {
    bool ok      = true;
    auto pattern = *example::multitap_pattern(k_rate, 120.0);
    ok           = ok && pattern.backing_sizes()[0] <= s_line.size();
    pattern.reset(s_memory.state, catenae::backing<example::pattern_taps_t>(s_line));

    // At 120 beats a minute: each tap's arrival at its beat, at its gain and place. The line holds
    // two seconds, so after 1,563 callbacks the impulse has left it.
    std::array<arrival, 4> found{};
    std::printf("at 120 beats a minute:\n");
    ok = arrivals_hold(found, impulse(pattern, 1563, found), 120.0) && ok;

    // At 90: each tap glides to its new time, within 1 % of it in a quarter second and at rest in
    // less than four times that; after it, the same pattern at the new beats.
    ok = set_tempo(pattern, 90.0) && ok;
    silence(pattern, 1000);
    std::array<arrival, 4> later{};
    std::printf("at 90 beats a minute, the taps glided there:\n");
    ok = arrivals_hold(later, impulse(pattern, 1563, later), 90.0) && ok;

    // A tap's pan moved from the left to the right over 960 frames, the others silent. A constant
    // through the first tap reaches it after 1,000 callbacks, and its power stands at 0 dB.
    std::array<float, 4> gains{1.0f, 0.0f, 0.0f, 0.0f};
    std::array<float, 4> pans{-1.0f, 1.0f, -0.5f, 0.5f};
    set_pan(pattern, gains, pans, 0);
    static_cast<void>(least_power_db(pattern, 1000, [](std::size_t) {}));
    const double settled = least_power_db(pattern, 1, [](std::size_t) {});
    // One ramp of the mix: its coefficients move in a straight line, and the power dips 3 dB.
    pans[0]               = 1.0f;
    const double one_ramp = least_power_db(pattern, 15, [&](std::size_t call) {
        if (call == 0) {
            set_pan(pattern, gains, pans, 960);
        }
    });
    // Back to the left, then the host's remedy: a new matrix every callback along the equal-power
    // path, each ramped over its 64 frames.
    pans[0] = -1.0f;
    set_pan(pattern, gains, pans, 0);
    static_cast<void>(least_power_db(pattern, 1, [](std::size_t) {})); // taken up at once
    const double stepped = least_power_db(pattern, 15, [&](std::size_t call) {
        pans[0] = -1.0f + 2.0f * static_cast<float>(call + 1) / 15.0f;
        set_pan(pattern, gains, pans, 64);
    });
    std::printf("a pan across in 960 frames: %+.3f dB at rest, %+.3f by one ramp, %+.3f by 15 steps\n", settled,
                one_ramp, stepped);
    ok = ok && std::fabs(settled) < 1e-4 && std::fabs(one_ramp + 3.01) < 0.01 && stepped > -0.013;

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
