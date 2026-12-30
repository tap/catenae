/// @file third_octaves.cpp
/// @brief The analyzer of third_octaves.h in callbacks of 64 frames: a result leaves the audio thread
/// through a mailbox and a change of weighting reaches it through another; two tones read in their
/// bands, their fall under F and under S, and the same analyzer at 44.1 kHz (guide: A real-time
/// analyzer). The program takes the audio thread's part and the reader's in turn, on one thread, so it
/// runs on a board with none to spare.
//
// Copyright 2026 Timothy Place

#include "third_octaves.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/config.h"
#include "catenae/expected.h"
#include "catenae/mailbox.h"
#include "flush_to_zero.h"

namespace {

    // ANCHOR: memory
    /// What the reader's thread is given: a mean square a band a channel, copied out of the chain's
    /// state.
    using levels_t = example::third_octaves_t::result_type;

    CATENAE_CONSTINIT example::analyzer_t s_analyzer = example::analyzer;
    CATENAE_CONSTINIT catenae::memory_of<example::analyzer_t> s_memory{};
    CATENAE_CONSTINIT catenae::mailbox<levels_t> s_levels{}; // from the audio thread
    CATENAE_CONSTINIT catenae::mailbox<float> s_weighting{}; // to it

    /// The words of the analyzer at a rate learnt at run time, which it views.
    CATENAE_CONSTINIT example::band_words s_words{};
    // ANCHOR_END: memory

    // ANCHOR: callback
    /// The audio thread: a new weighting is taken before the call, and a new result posted after it,
    /// where the meter has one. Nothing here converts or waits. `seen` is the count of results at the
    /// last call.
    void callback(const std::array<float, 64 * 2>& in, std::array<float, 64 * 2>& out, std::uint32_t& seen) noexcept {
        s_weighting.take([](float coefficient) { example::set_weighting(s_analyzer, coefficient); });
        s_analyzer.process(s_memory, in, out);
        const auto& meter = s_analyzer.stage<example::third_octaves_t>();
        const auto& state = example::analyzer_t::stage_state<example::third_octaves_t>(s_memory.state);
        if (meter.results_ready(state) != seen) {
            seen = meter.results_ready(state);
            s_levels.post(meter.result(state));
        }
    }
    // ANCHOR_END: callback

    /// The bands of the two tones played, 1 kHz on the left and 100 Hz on the right.
    constexpr std::array<std::size_t, 2> tone_band = {{17, 7}};

    // ANCHOR: read
    /// The reader, on its own thread: the newest result in decibels, each band above -40 dB, and what
    /// each channel's tone reads in its band.
    std::array<double, 2> read_newest(const char* when) {
        std::array<double, 2> tones{};
        s_levels.take([&](const levels_t& levels) {
            std::printf("%s:\n", when);
            for (std::size_t c = 0; c < 2; ++c) {
                std::printf("  %s", c == 0 ? "left: " : "right:");
                for (std::size_t b = 0; b < 31; ++b) {
                    const auto db = static_cast<double>(example::third_octaves_t::decibels(levels[2 * b + c]));
                    if (db > -40.0) {
                        std::printf(" %.0f Hz %.2f dB;", static_cast<double>(example::third_octave_centres.centre[b]),
                                    db);
                    }
                    tones[c] = b == tone_band[c] ? db : tones[c];
                }
                std::printf("\n");
            }
        });
        return tones;
    }
    // ANCHOR_END: read

    /// `calls` callbacks: a sine of 1 kHz at half of full scale on the left and one of 100 Hz at a
    /// quarter on the right, each times `level`, at `rate` hertz. False where a callback changed a bit.
    bool play(float level, std::uint32_t rate, std::size_t calls, std::uint32_t& seen) {
        std::array<float, 64 * 2> in{};
        std::array<float, 64 * 2> out{};
        bool                      same = true;
        std::uint32_t             n    = 0;
        for (std::size_t call = 0; call < calls; ++call) {
            for (std::size_t f = 0; f < 64; ++f, ++n) {
                const auto turns = [&](std::uint32_t hertz) {
                    return static_cast<float>(n % rate * hertz % rate) / static_cast<float>(rate);
                };
                in[2 * f]     = level * 0.5f * std::sin(6.2831853f * turns(1000));
                in[2 * f + 1] = level * 0.25f * std::sin(6.2831853f * turns(100));
            }
            callback(in, out, seen);
            same = same && std::memcmp(in.data(), out.data(), sizeof in) == 0;
        }
        return same;
    }

    /// Whether each channel's level is its `want`, within `tolerance`.
    bool near_to(const std::array<double, 2>& db, double left, double right, double tolerance) {
        return std::fabs(db[0] - left) < tolerance && std::fabs(db[1] - right) < tolerance;
    }

} // namespace


int main() {
#if CATENAE_FLUSH_TO_ZERO
    example::flush_subnormals_on_this_thread(); // the audio thread's, before its first callback (AOU-008)
#endif
    // A result holds no view, so a mailbox carries it; the chain views its bands' table, and none does.
    static_assert(!catenae::holds_view<levels_t>::value && catenae::holds_view<example::analyzer_t>::value,
                  "the levels cross between threads, and the analyzer does not");
    s_analyzer.reset(s_memory.state);
    std::uint32_t seen = 0;

    // A second of the two tones: each reads its mean square, half the square of its amplitude.
    bool       ok    = play(1.0f, 48000, 750, seen);
    const auto tones = read_newest("a second of two tones");
    ok               = near_to(tones, -9.03, -15.05, 0.05) && ok;

    // A quarter of a second of silence, F; then S, posted by the thread that reads, and another. A
    // level falls 8.69 dB in the first and 1.09 in the second, but that a band's own delay, longer the
    // lower the band, holds the first fall back.
    ok              = play(0.0f, 48000, 188, seen) && ok;
    const auto fast = read_newest("a quarter of a second of silence, F");
    s_weighting.post(example::slow_48k);
    ok              = play(0.0f, 48000, 188, seen) && ok;
    const auto slow = read_newest("a quarter more, S");
    ok              = near_to(fast, tones[0] - 8.6, tones[1] - 7.9, 0.2) && ok;
    ok              = near_to(slow, fast[0] - 1.11, fast[1] - 1.11, 0.05) && ok;

    // The 48 kHz stream's last moments: a result no reader takes and a weighting no callback does.
    ok = play(0.0f, 48000, 8, seen) && ok;
    s_weighting.post(example::slow_48k);

    // ANCHOR: learnt
    // The device opens at 44.1 kHz. While neither the callback nor the display's thread runs, the
    // analyzer is made at that rate, and the mailboxes are emptied of the old rate's levels and
    // weighting. Where none is made, the stream starts without one: the old analyzer's bands are
    // another rate's.
    const auto made = example::analyzer_at(44100.0f, s_words);
    if (made) {
        s_analyzer = *made;
        s_analyzer.reset(s_memory.state);
        s_levels.reset();
        s_weighting.reset();
        seen = 0;
    }
    // ANCHOR_END: learnt
    // Neither is taken after the change.
    ok = made.has_value() && !s_weighting.take([](float) {}) && !s_levels.take([](const levels_t&) {}) && ok;
    ok = play(1.0f, 44100, 690, seen) && ok;
    const auto then = read_newest("a second of the two at 44.1 kHz");
    ok              = near_to(then, -9.03, -15.05, 0.05) && ok;

    // At 32 kHz at_rate() refuses the list, whose last centre is past Nyquist; at 192 kHz the designer
    // refuses the 20 Hz band, whose lower edge is under float's lowest. The table asked with is not the
    // one the analyzer above views.
    static example::band_words other{};
    for (const float rate : {32000.0f, 192000.0f}) {
        const auto refused = example::analyzer_at(rate, other);
        std::printf("at %.0f Hz: %s\n", static_cast<double>(rate),
                    refused ? "made" : catenae::status_words(refused.error()));
        ok = !refused && refused.error() == catenae::status::out_of_range && ok;
    }

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
