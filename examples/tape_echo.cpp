/// @file tape_echo.cpp
/// @brief The echo, the chorus and the flanger of tape_echo.h at 48 kHz: an impulse heard again
/// 375 ms later and then darker each time round; the knob turned to 250 ms and back under a tone,
/// its repeats bending up and then down; and the chorus's and the flanger's LFOs making their times
/// (guide: A tape-loop echo).
//
// Copyright 2026 Timothy Place

#include "tape_echo.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "catenae/span.h"
#include "flush_to_zero.h"

namespace {

    // ANCHOR: memory
    /// The echo's line, the caller's: two seconds of stereo and the read's two frames of reach.
    constexpr std::size_t k_line_values = 2 * (96000 + 2);
    CATENAE_CONSTINIT std::array<float, k_line_values> s_line{};

    /// The chorus's and the flanger's lines, and every chain's memory, static.
    CATENAE_CONSTINIT std::array<float, 2 * (1152 + 2)> s_chorus_line{};
    CATENAE_CONSTINIT std::array<float, 2 * (256 + 2)> s_flanger_line{};
    CATENAE_CONSTINIT catenae::memory_of<catenae::chain<example::tape_echo_t>> s_memory{};
    CATENAE_CONSTINIT catenae::memory_of<catenae::chain<example::chorus_t>> s_chorus_memory{};
    CATENAE_CONSTINIT catenae::memory_of<catenae::chain<example::flanger_t>> s_flanger_memory{};
    CATENAE_CONSTINIT catenae::memory_of<decltype(example::chorus_lfo)> s_chorus_lfo_memory{};
    CATENAE_CONSTINIT catenae::memory_of<decltype(example::flanger_lfo)> s_flanger_lfo_memory{};
    // ANCHOR_END: memory

    using echo_path    = catenae::chain<example::tape_echo_t>;
    using chorus_path  = catenae::chain<example::chorus_t>;
    using flanger_path = catenae::chain<example::flanger_t>;

    /// A buffer of 64 frames of stereo, and one of a control.
    using buffer = std::array<float, 64 * 2>;
    using times  = std::array<float, 64>;

    // ANCHOR: callback
    /// A callback of 64 frames through the echo.
    void callback(const echo_path& echo, const buffer& in, buffer& out) noexcept {
        echo.process(s_memory, in, out);
    }

    /// A callback of 64 frames through the chorus: its LFO's times first, then the chorus with them.
    void chorus_callback(const chorus_path& chorus, const buffer& in, buffer& out, times& time) noexcept {
        static constexpr times clock{};
        example::chorus_lfo.process(s_chorus_lfo_memory, clock, time);
        chorus.process(s_chorus_memory, in, out, catenae::control<example::chorus_t, catenae::unit::frames>(time));
    }
    // ANCHOR_END: callback

    /// A callback of 64 frames through the flanger, as the chorus's.
    void flanger_callback(const flanger_path& flanger, const buffer& in, buffer& out, times& time) noexcept {
        static constexpr times clock{};
        example::flanger_lfo.process(s_flanger_lfo_memory, clock, time);
        flanger.process(s_flanger_memory, in, out, catenae::control<example::flanger_t, catenae::unit::frames>(time));
    }

    /// Whether `a` and `b` are the same bits.
    bool same(float a, float b) noexcept {
        return std::memcmp(&a, &b, sizeof(float)) == 0;
    }

    /// The pitch of a stretch of a tone, in hertz: its rising crossings of zero, each placed
    /// between its two frames, over the time from the first to the last.
    class pitch {
      public:
        /// Takes the next frame's value.
        void take(float v) noexcept {
            if (m_previous < 0.0f && v >= 0.0f) {
                const double at = static_cast<double>(m_frame) - 1.0
                                  + static_cast<double>(m_previous) / static_cast<double>(m_previous - v);
                if (m_crossings == 0) {
                    m_first = at;
                }
                m_last = at;
                ++m_crossings;
            }
            m_previous = v;
            ++m_frame;
        }

        /// The pitch since the last reading, or 0 over fewer than two crossings; then starts again.
        double read() noexcept {
            const double hz =
                m_crossings < 2 ? 0.0 : static_cast<double>(m_crossings - 1) * example::echo_rate / (m_last - m_first);
            m_crossings = 0;
            return hz;
        }

      private:
        float       m_previous  = 0.0f;
        std::size_t m_frame     = 0;
        std::size_t m_crossings = 0;
        double      m_first     = 0.0;
        double      m_last      = 0.0;
    };

    /// An impulse at frame 0, in both channels. Its first repeat is the line read exactly at 18,000
    /// frames, the wet gain times 1; its second has been through the low-pass once, and is spread
    /// and lower.
    bool repeats_darken(echo_path& echo) noexcept {
        buffer      in{};
        buffer      out{};
        float       first     = 0.0f;
        float       second    = 0.0f;
        std::size_t first_at  = 0;
        std::size_t second_at = 0;
        in[0]                 = 1.0f;
        in[1]                 = 1.0f;
        for (std::size_t call = 0; call < 36100 / 64; ++call) {
            callback(echo, in, out);
            in.fill(0.0f);
            for (std::size_t f = 0; f < 64; ++f) {
                const std::size_t frame = call * 64 + f;
                const float       v     = std::fabs(out[2 * f]);
                if (frame > 1000 && frame < 27000 && v > first) {
                    first    = v;
                    first_at = frame;
                }
                if (frame >= 27000 && v > second) {
                    second    = v;
                    second_at = frame;
                }
            }
        }
        const float wet = echo.stage<0>().design().wet();
        std::printf("an impulse returns at frame %zu as %.4f, the wet gain, and at %zu as %.4f\n", first_at,
                    static_cast<double>(first), second_at, static_cast<double>(second));
        return first_at == 18000 && same(first, wet) && second_at > 36000 && second_at < 36010 && second < 0.5f * wet;
    }


    /// The knob under a tone of 1 kHz, the repeats alone: a new echo, no feedback, the mix at 1.
    /// The tone fills the line; the knob turns to 250 ms; a second later to 375 again. The pitch is
    /// read every 32 ms, 1,536 frames.
    bool knob_bends(echo_path& repeats) noexcept {
        buffer      in{};
        buffer      out{};
        pitch       heard;
        double      highest = 0.0;
        double      lowest  = 1e9;
        double      settled = 0.0;
        std::size_t frame   = 0;
        for (std::size_t call = 0; call < 5 * 48000 / 64; ++call) {
            // ANCHOR: knob
            if (frame == 2 * 48000) {
                const auto turned = example::tape_design(250.0, 0.0f, 1.0f);
                if (turned) {
                    catenae::apply_design<example::tape_echo_t>(repeats, *turned);
                }
            }
            // ANCHOR_END: knob
            if (frame == 3 * 48000) {
                const auto back = example::tape_design(375.0, 0.0f, 1.0f);
                if (back) {
                    catenae::apply_design<example::tape_echo_t>(repeats, *back);
                }
            }
            for (std::size_t f = 0; f < 64; ++f) {
                const auto v = static_cast<float>(
                    0.25 * std::sin(2.0 * 3.14159265358979323846 * 1000.0 * static_cast<double>(frame + f) / 48000.0));
                in[2 * f]     = v;
                in[2 * f + 1] = v;
            }
            callback(repeats, in, out);
            for (std::size_t f = 0; f < 64; ++f) {
                heard.take(out[2 * f]);
            }
            frame += 64;
            if (frame % 1536 == 0) {
                const double hz = heard.read();
                if (frame > 2 * 48000) {
                    highest = std::max(highest, hz);
                    lowest  = hz > 0.0 ? std::min(lowest, hz) : lowest;
                    settled = hz;
                }
            }
        }
        std::printf("the knob to 250 ms bends the repeats up to %.0f Hz, back to 375 ms down to %.0f Hz;"
                    " settled, %.2f Hz\n",
                    highest, lowest, settled);
        // The card's bound on a glide's speed, 2.4421 times its jump over its frames, is 0.6105 frames
        // a frame here: the pitch stays within 1000 times 1 +- 0.6105.
        return highest > 1550.0 && highest < 1610.6 && lowest > 389.4 && lowest < 450.0
               && std::fabs(settled - 1000.0) < 0.5;
    }


    /// What a swept delay made of an impulse at frame 0: the least and longest times its LFO made,
    /// and the frame of its loudest output after frame 0 and before `within`.
    struct swept {
        float       least = 1e9f;
        float       most  = 0.0f;
        std::size_t heard = 0;
        float       level = 0.0f;

        void take(std::size_t at, const buffer& out, const times& time, std::size_t within) noexcept {
            for (std::size_t f = 0; f < 64; ++f) {
                const float v = std::fabs(out[2 * f]);
                if (at + f > 0 && at + f < within && v > level) {
                    level = v;
                    heard = at + f;
                }
                least = std::min(least, time[f]);
                most  = std::max(most, time[f]);
            }
        }
    };


    /// The chorus and the flanger over five seconds of their LFOs: the times each makes, and an
    /// impulse at frame 0 heard where the time and the frames since meet.
    bool lfos_sweep(const chorus_path& chorus_chain, const flanger_path& flanger_chain) noexcept {
        buffer chorus_in{};
        buffer flanger_in{};
        buffer out{};
        times  time{};
        swept  chorus;
        swept  flanger;
        chorus_in[0]  = 1.0f;
        flanger_in[0] = 1.0f;
        for (std::size_t call = 0; call < 5 * 48000 / 64; ++call) {
            chorus_callback(chorus_chain, chorus_in, out, time);
            chorus.take(call * 64, out, time, 5 * 48000);
            flanger_callback(flanger_chain, flanger_in, out, time);
            flanger.take(call * 64, out, time, 200);
            chorus_in.fill(0.0f);
            flanger_in.fill(0.0f);
        }
        std::printf("the chorus's times run %.2f to %.2f frames; its impulse is heard at frame %zu\n",
                    static_cast<double>(chorus.least), static_cast<double>(chorus.most), chorus.heard);
        std::printf("the flanger's times run %.2f to %.2f frames; its impulse is heard at frame %zu\n",
                    static_cast<double>(flanger.least), static_cast<double>(flanger.most), flanger.heard);
        return std::fabs(chorus.least - 864.0f) < 0.01f && std::fabs(chorus.most - 1056.0f) < 0.01f
               && std::fabs(flanger.least - 24.0f) < 0.01f && std::fabs(flanger.most - 240.0f) < 0.01f
               && chorus.heard >= 969 && chorus.heard <= 971 && flanger.heard == 132;
    }

} // namespace


int main() {
#if CATENAE_FLUSH_TO_ZERO
    example::flush_subnormals_on_this_thread(); // the audio thread's, before its first callback (AOU-008)
#endif
    // ANCHOR: reset
    // The knob at 375 ms, the repeats at a half, the mix equal. The line is sized by the chain and
    // bound at the reset.
    auto made = example::tape_echo(375.0, 0.5f, 0.5f);
    if (!made || made->backing_sizes()[0] > s_line.size()) {
        std::printf("CATENAE_EXAMPLE_DONE ok=0\n");
        return 1;
    }
    echo_path& echo = *made;
    echo.reset(s_memory.state,
               catenae::backing<example::tape_echo_t>(catenae::span<float>(s_line.data(), echo.backing_sizes()[0])));
    // ANCHOR_END: reset
    bool ok = repeats_darken(echo);

    auto alone = example::tape_echo(375.0, 0.0f, 1.0f);
    if (!alone) {
        std::printf("CATENAE_EXAMPLE_DONE ok=0\n");
        return 1;
    }
    echo_path& repeats = *alone;
    repeats.reset(s_memory.state, catenae::backing<example::tape_echo_t>(
                                      catenae::span<float>(s_line.data(), repeats.backing_sizes()[0])));
    ok = knob_bends(repeats) && ok;

    auto chorus  = example::chorus();
    auto flanger = example::flanger();
    if (!chorus || !flanger) {
        std::printf("CATENAE_EXAMPLE_DONE ok=0\n");
        return 1;
    }
    const chorus_path  chorus_chain  = catenae::chain(*chorus);
    const flanger_path flanger_chain = catenae::chain(*flanger);
    chorus_chain.reset(s_chorus_memory.state, catenae::backing<example::chorus_t>(s_chorus_line));
    flanger_chain.reset(s_flanger_memory.state, catenae::backing<example::flanger_t>(s_flanger_line));
    example::chorus_lfo.reset(s_chorus_lfo_memory.state);
    example::flanger_lfo.reset(s_flanger_lfo_memory.state);
    ok = lfos_sweep(chorus_chain, flanger_chain) && ok;

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
