/// @file leveling.cpp
/// @brief The strips of examples/leveling.h, and what the leveler's two choices buy: a gain that
/// holds through a pause, and a ceiling at an onset; and a programme brought toward a loudness
/// (guide: Leveling).
//
// Copyright 2026 Timothy Place

#include "leveling.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "catenae/compiler.h"
#include "catenae/config.h"
#include "catenae/noise.h"
#include "flush_to_zero.h"

namespace {

    // ANCHOR: callback
    // The memory: the microphone's state and workspace, plain storage in .bss.
    CATENAE_CONSTINIT catenae::memory_of<example::microphone_strip_t> s_microphone{};

    void reset_microphone() noexcept {
        example::microphone_strip.reset(s_microphone.state);
    } // once, before the first callback

    void microphone_callback(std::array<float, 64>& block) noexcept {
        example::microphone_strip.process(s_microphone, block, block); // in place
    }

    // ANCHOR_END: callback

    // ANCHOR: ungated
    // A leveler whose gain moves on every frame: the same spec with its gate at -100 dB, under any
    // room. Made at run time, outside the audio path.
    catenae::expected<catenae::agc<float, 1>, catenae::status> make_ungated() noexcept {
        return catenae::agc<float, 1>::make(example::microphone_spec.with_gate_db(-100.0));
    }

    // ANCHOR_END: ungated

    constexpr std::size_t k_rate = 48000; // frames a second

    double db(double x) {
        return 20.0 * std::log10(x);
    }

    /// Noise on `Ch` channels, uniform, at an RMS of `rms_db` dB a channel; its level can change.
    template <std::size_t Ch>
    class source {
      public:
        explicit source(std::uint32_t seed) noexcept
        : m_noise(1.0f, seed) {
            m_noise.reset(m_state);
        }

        /// `out`'s frames, at `rms_db`.
        void fill(double rms_db, catenae::span<float> out) noexcept {
            const double amplitude = std::sqrt(3.0) * std::pow(10.0, rms_db / 20.0); // uniform: RMS is A / sqrt(3)
            m_noise.set_design(m_noise.design().with_amplitude(static_cast<float>(amplitude)));
            m_noise.generate(m_state, out);
        }

      private:
        catenae::noise<float, Ch>                 m_noise;
        typename catenae::noise<float, Ch>::state m_state{};
    };

    /// The level of a block's samples, accumulated: a sum of squares and a count.
    struct level {
        double      squares = 0.0;
        std::size_t samples = 0;

        void add(catenae::span<const float> v) noexcept {
            for (const float x : v) {
                squares += static_cast<double>(x) * static_cast<double>(x);
            }
            samples += v.size();
        }

        double rms_db() const noexcept {
            return 10.0 * std::log10(squares / static_cast<double>(samples));
        }
    };

    /// A talker at -20 dB for 3 s, then 10 s of a room at -60 dB, through `stage` alone: the
    /// room's level as it leaves, over the pause's last second.
    template <typename Stage>
    double room_after_a_pause(const Stage& stage) {
        const auto c = catenae::chain(stage);
        using c_t    = decltype(c);
        std::vector<catenae::memory_of<c_t>> memory(1);
        c.reset(memory[0].state);
        source<1>             talker(0x2545F491u);
        std::array<float, 64> block{};
        level                 room;
        for (std::size_t at = 0; at < 13 * k_rate; at += 64) {
            talker.fill(at < 3 * k_rate ? -20.0 : -60.0, block);
            c.process(memory[0], block, block);
            if (at >= 12 * k_rate) {
                room.add(block);
            }
        }
        return room.rms_db();
    }

    /// A quiet talker at -44 dB for 12 s, then a step of 40 dB for half a second, through the
    /// microphone's strip in its callback: the talker's level as it leaves over the last second
    /// before the step, the leveler's gain at the step, and the largest sample after it.
    void onset(double& quiet_out, double& gain_at_step, double& peak) {
        reset_microphone();
        source<1>             talker(0x9E3779B9u);
        std::array<float, 64> block{};
        level                 quiet;
        peak = 0.0;
        for (std::size_t at = 0; at < 25 * k_rate / 2; at += 64) {
            if (at == 12 * k_rate) {
                const auto& leveler =
                    example::microphone_strip_t::stage_state<example::microphone_agc_t>(s_microphone.state);
                gain_at_step = db(static_cast<double>(leveler.applied));
            }
            talker.fill(at < 12 * k_rate ? -44.0 : -4.0, block);
            microphone_callback(block);
            if (at >= 11 * k_rate && at < 12 * k_rate) {
                quiet.add(block);
            }
            for (const float x : block) {
                peak = std::fmax(peak, std::fabs(static_cast<double>(x)));
            }
        }
        quiet_out = quiet.rms_db();
    }

    CATENAE_CONSTINIT catenae::memory_of<example::programme_strip_t> s_programme{};
    CATENAE_CONSTINIT catenae::memory_of<example::programme_meters_t> s_meter_in{};
    CATENAE_CONSTINIT catenae::memory_of<example::programme_meters_t> s_meter_out{};

    /// The integrated loudness a meter has read, LUFS.
    double integrated(const catenae::memory_of<example::programme_meters_t>& meter) {
        const auto& m = example::programme_meters.stage<example::loudness>();
        const auto& s = example::programme_meters_t::stage_state<example::loudness>(meter.state);
        return static_cast<double>(example::loudness_t::lufs(m.result(s).integrated));
    }

    /// Stereo noise for 10 s through the programme's strip, each channel its own sequence: the
    /// integrated loudness of what goes in and of what comes out over the last 4 s.
    void programme(double rms_db, double& in_lufs, double& out_lufs) {
        example::programme_strip.reset(s_programme.state);
        example::programme_meters.reset(s_meter_in.state);
        example::programme_meters.reset(s_meter_out.state);
        source<2>                 programme(0x6A09E667u);
        std::array<float, 64 * 2> in{};
        std::array<float, 64 * 2> out{};
        for (std::size_t at = 0; at < 10 * k_rate; at += 64) {
            programme.fill(rms_db, in);
            example::programme_strip.process(s_programme, in, out);
            if (at >= 6 * k_rate) {
                example::programme_meters.process(s_meter_in, in, in);
                example::programme_meters.process(s_meter_out, out, out);
            }
        }
        in_lufs  = integrated(s_meter_in);
        out_lufs = integrated(s_meter_out);
    }

} // namespace


int main() {
#if CATENAE_FLUSH_TO_ZERO
    example::flush_subnormals_on_this_thread(); // once, before the first callback (AOU-008)
#endif
    bool       ok      = true;
    const auto ungated = make_ungated();
    ok                 = ok && ungated.has_value();
    if (!ok) {
        return 1;
    }
    const double room_ungated = room_after_a_pause(*ungated);
    const double room_gated   = room_after_a_pause(example::microphone_agc_t{example::microphone_design});
    std::printf(
        "a 10 s pause, the room at -60 dB: it leaves at %.1f dB with no gate, %.1f dB with the gate at -50 dB\n",
        room_ungated, room_gated);
    ok = ok && room_ungated > -40.0 && std::fabs(room_gated + 60.0) < 0.5;

    double quiet = 0.0;
    double gain  = 0.0;
    double peak  = 0.0;
    onset(quiet, gain, peak);
    const double ceiling = static_cast<double>(example::ceiling_design.numbers().ceiling);
    std::printf("a talker at -44 dB leaves at %.1f dB; the gain at a 40 dB step %+.1f dB; after it the largest sample "
                "%.6f, the ceiling %.6f\n",
                quiet, gain, peak, ceiling);
    ok = ok && std::fabs(quiet + 20.0) < 1.5 && gain > 20.0 && peak <= ceiling;

    double in_lufs  = 0.0;
    double out_lufs = 0.0;
    programme(-22.0, in_lufs, out_lufs);
    std::printf("a programme of noise at %.1f LUFS leaves at %.1f LUFS\n", in_lufs, out_lufs);
    ok = ok && std::fabs(out_lufs + 23.0) < 0.2;

    const unsigned long voice = sizeof(catenae::state_of<example::microphone_strip_t>);
    const unsigned long work  = sizeof(catenae::workspace_of<example::microphone_strip_t>);
    const unsigned long pv    = sizeof(catenae::state_of<example::programme_strip_t>);
    const unsigned long pw    = sizeof(catenae::workspace_of<example::programme_strip_t>);
    std::printf("the microphone: a voice %lu bytes, the workspace %lu; the programme: %lu and %lu\n", voice, work, pv,
                pw);
    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
