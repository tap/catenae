/// @file freeze.cpp
/// @brief The freeze of freeze.h at 48 kHz in callbacks of 64 frames: a stereo chord passed
/// through, then frozen, its last quarter second played round as it was, an octave down and
/// backward, and passed through again (guide: A line of your own).
//
// Copyright 2026 Timothy Place

#include "freeze.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "catenae/compiler.h"

namespace {

    // ANCHOR: memory
    /// The freeze's line, the caller's: a second of stereo and the read's four frames more.
    constexpr std::size_t k_line_values = 2 * (48000 + 4);
    CATENAE_CONSTINIT std::array<float, k_line_values> s_line{};
    CATENAE_CONSTINIT catenae::memory_of<example::freezing_t> s_memory{};
    // ANCHOR_END: memory

    using buffer = std::array<float, 64 * 2>;

    // ANCHOR: callback
    /// A callback of 64 frames.
    void callback(const example::freezing_t& freezing, const buffer& in, buffer& out) noexcept {
        freezing.process(s_memory, in, out);
    }

    /// What a host does between callbacks when its button or its knob moves: a new design.
    void set(example::freezing_t& freezing, bool frozen, float speed) noexcept {
        example::freeze_design design = freezing.stage<example::freeze_t>().design();
        design.frozen                 = frozen;
        design.speed                  = speed;
        catenae::apply_design<example::freeze_t>(freezing, design);
    }
    // ANCHOR_END: callback

    constexpr double k_pi   = 3.14159265358979323846;
    constexpr double k_rate = 48000.0;

    /// The chord: 480 Hz on the left and 720 Hz on the right at half of full scale. A quarter
    /// second holds 120 periods of the one and 180 of the other, so the loop's ends meet.
    void chord(std::size_t first, buffer& in) noexcept {
        for (std::size_t f = 0; f < 64; ++f) {
            const double t = static_cast<double>(first + f) / k_rate;
            in[2 * f]      = static_cast<float>(0.5 * std::sin(2.0 * k_pi * 480.0 * t));
            in[2 * f + 1]  = static_cast<float>(0.5 * std::sin(2.0 * k_pi * 720.0 * t));
        }
    }

    /// A tone's amplitude at `hz` in `frames` values of one channel of `x`: the DFT's bin there,
    /// by Goertzel's recurrence, times 2 / frames, over a whole number of the tone's periods.
    double amplitude(const float* x, std::size_t channel, std::size_t frames, double hz) {
        const double w  = 2.0 * k_pi * hz / k_rate;
        const double c  = 2.0 * std::cos(w);
        double       s1 = 0.0;
        double       s2 = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            const double s0 = static_cast<double>(x[(2 * n) + channel]) + c * s1 - s2;
            s2              = s1;
            s1              = s0;
        }
        const double re = s1 - s2 * std::cos(w);
        const double im = s2 * std::sin(w);
        return 2.0 * std::sqrt(re * re + im * im) / static_cast<double>(frames);
    }

    /// A stretch of the output, kept to be measured: `calls` callbacks of 64 frames.
    template <std::size_t Calls>
    struct kept {
        std::array<float, Calls * 64 * 2> values{};

        void run(const example::freezing_t& freezing, std::size_t& frame) noexcept {
            buffer in{};
            buffer out{};
            for (std::size_t call = 0; call < Calls; ++call) {
                chord(frame, in);
                callback(freezing, in, out);
                std::copy(out.begin(), out.end(), values.begin() + static_cast<std::ptrdiff_t>(call * 128));
                frame += 64;
            }
        }
    };

} // namespace


int main() {
    bool ok       = true;
    auto freezing = catenae::chain(example::freeze_t{example::freeze_design{}});
    freezing.reset(s_memory.state, catenae::backing<example::freeze_t>(s_line));
    std::size_t frame = 0;

    // Half a second passed through: each frame leaves as it came.
    static kept<375> through;
    through.run(freezing, frame);
    bool exact = true;
    for (std::size_t i = 0; i < through.values.size(); ++i) {
        buffer in{};
        chord((i / 128) * 64, in);
        exact = exact && std::memcmp(&through.values[i], &in[i % 128], sizeof(float)) == 0;
    }
    std::printf("not frozen, %s\n", exact ? "the output is the input, bit for bit" : "the output is NOT the input");
    ok = ok && exact;

    // Frozen at a speed of 1: the quarter second before the newest frame, round and round, the
    // tones as they were and the loop's seam no larger a step than the tones' own.
    set(freezing, true, 1.0f);
    static kept<375> as_written;
    as_written.run(freezing, frame);
    float largest = 0.0f;
    for (std::size_t n = 1; n < 24000; ++n) {
        largest = std::max(largest, std::fabs(as_written.values[2 * n] - as_written.values[2 * (n - 1)]));
    }
    const double left  = amplitude(as_written.values.data(), 0, 24000, 480.0);
    const double right = amplitude(as_written.values.data(), 1, 24000, 720.0);
    std::printf("frozen: %.4f at 480 Hz, %.4f at 720 Hz; the largest step on the left %.4f, the tone's own %.4f\n",
                left, right, static_cast<double>(largest), 2.0 * 0.5 * std::sin(k_pi * 480.0 / k_rate));
    ok = ok && std::fabs(left - 0.5) < 1e-3 && std::fabs(right - 0.5) < 1e-3;
    ok = ok && static_cast<double>(largest) < 2.0 * 0.5 * std::sin(k_pi * 480.0 / k_rate) + 1e-4;

    // At half speed, an octave down: the loop takes half a second and the tones are at half their
    // pitch.
    set(freezing, true, 0.5f);
    static kept<375> octave_down;
    octave_down.run(freezing, frame);
    const double low_left  = amplitude(octave_down.values.data(), 0, 24000, 240.0);
    const double low_right = amplitude(octave_down.values.data(), 1, 24000, 360.0);
    std::printf("at half speed: %.4f at 240 Hz, %.4f at 360 Hz\n", low_left, low_right);
    ok = ok && std::fabs(low_left - 0.5) < 2e-3 && std::fabs(low_right - 0.5) < 2e-3;

    // Backward: a tone read backward is the same tone.
    set(freezing, true, -1.0f);
    static kept<375> backward;
    backward.run(freezing, frame);
    const double back_left = amplitude(backward.values.data(), 0, 24000, 480.0);
    std::printf("backward: %.4f at 480 Hz\n", back_left);
    ok = ok && std::fabs(back_left - 0.5) < 1e-3;

    // Not frozen again: the input passes as it comes.
    set(freezing, false, 1.0f);
    buffer in{};
    buffer out{};
    chord(frame, in);
    callback(freezing, in, out);
    const bool again = std::memcmp(in.data(), out.data(), sizeof in) == 0;
    std::printf("not frozen again, %s\n", again ? "the output is the input" : "the output is NOT the input");
    ok = ok && again;

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
