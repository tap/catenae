/// @file midi_probe.cpp
/// @brief The link-stage gate's probe image for the MIDI queue (D36, PLAN.md 7.3): examples/midi_voice.h's
/// voice played from a queue by `play`, its handler setting the level and the pitch and writing the
/// controls through the two chains that make them, and the producer's side, a byte parsed, translated,
/// stamped and pushed, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. Every design here is a constant: the audio path is the
// voice, an oscillator under a frequency control, a gain and the filter under a cutoff control,
// and the two chains of gain, offset and octaves_to_frequency that make those controls; the
// producer's is the compiled parser, translation and frame clock, integers alone.
//
// The stack measured for the callback is of a call in which no packet falls due: the probe's one
// callback is the first buffer, and its Note On is due in the next, so the handler does not run in
// the measured call. The static bound and the gate read the whole image, the handler with it.

#include <array>
#include <cstddef>
#include <cstdint>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/midi.h"
#include "catenae/play.h"
#include "midi_voice.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    /// A callback's buffers, fixed extents: 64 stereo frames, and a control's 64 values.
    using stereo  = std::array<float, 64 * 2>;
    using control = std::array<float, 64>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_receive(std::uint8_t byte, std::uint32_t ticks) noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(std::uint32_t ticks, stereo& out) noexcept;

    namespace {

        CATENAE_CONSTINIT auto s_voice      = example::midi_voice;
        CATENAE_CONSTINIT auto s_pitch      = example::midi_pitch;
        CATENAE_CONSTINIT auto s_brightness = example::midi_brightness;
        CATENAE_CONSTINIT catenae::memory_of<example::midi_voice_t> s_voice_memory{};
        CATENAE_CONSTINIT catenae::memory_of<example::midi_pitch_t> s_pitch_memory{};
        CATENAE_CONSTINIT catenae::memory_of<example::midi_brightness_t> s_brightness_memory{};
        CATENAE_CONSTINIT catenae::frame_clock_state s_clock{};
        CATENAE_CONSTINIT catenae::midi_queue<64>::state s_queue{};
        CATENAE_CONSTINIT catenae::byte_parser_state s_parser{};
        CATENAE_CONSTINIT catenae::translator_state s_translator{};

        /// What the handler holds between packets, and the call's controls.
        struct held {
            float   bend       = 0.0f;
            float   brightness = 0.5f;
            control bend_in{};
            control brightness_in{};
            control frequency{};
            control cutoff{};
        };

        CATENAE_CONSTINIT held s_held{};

        /// The controls from `frame` to the call's end, through the chains that make them.
        void controls_from(std::size_t frame) noexcept {
            const std::size_t count = s_held.frequency.size() - frame;
            for (std::size_t i = frame; i < s_held.frequency.size(); ++i) {
                s_held.bend_in[i]       = s_held.bend;
                s_held.brightness_in[i] = s_held.brightness;
            }
            static_cast<void>(s_pitch.process(s_pitch_memory,
                                              catenae::span<const float>(s_held.bend_in).subspan(frame, count),
                                              catenae::span<float>(s_held.frequency).subspan(frame, count)));
            static_cast<void>(s_brightness.process(
                s_brightness_memory, catenae::span<const float>(s_held.brightness_in).subspan(frame, count),
                catenae::span<float>(s_held.cutoff).subspan(frame, count)));
        }

        /// The example's handler: a Note On opens the level and sets the pitch, a Note Off closes
        /// the level, pitch bend and controller 74 set what the controls are made from.
        void handle(const catenae::packet& p, std::size_t frame) noexcept {
            if (p.message_type() != 4u) {
                return;
            }
            const std::uint32_t status = (p.words[0] >> 20u) & 0xFu;
            const auto          index  = static_cast<int>((p.words[0] >> 8u) & 0x7Fu);
            if (status == 0x9u) {
                const float velocity = static_cast<float>(p.words[1] >> 16u) * (1.0f / 65536.0f);
                catenae::apply_design<example::midi_level>(s_voice, catenae::gain_design<float>{velocity, 96});
                catenae::apply_design<catenae::offset<float, 1>>(
                    s_pitch, catenae::offset_design<float>{(static_cast<float>(index - 69) / 12.0f) - 5.7693872f});
            }
            else if (status == 0x8u) {
                catenae::apply_design<example::midi_level>(s_voice, catenae::gain_design<float>{0.0f, 96});
            }
            else if (status == 0xEu) {
                s_held.bend = example::as_float(example::bend_word(p.words[1]));
            }
            else if (status == 0xBu && index == 74) {
                s_held.brightness = example::as_float(example::unit_word(p.words[1]));
            }
            controls_from(frame);
        }

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        s_voice.reset(s_voice_memory.state);
        s_pitch.reset(s_pitch_memory.state);
        s_brightness.reset(s_brightness_memory.state);
    }

    /// The producer's side: a byte parsed, each packet translated, stamped and pushed.
    CATENAE_PROBE_NOINLINE void probe_receive(std::uint8_t byte, std::uint32_t ticks) noexcept {
        catenae::byte_parser{}.feed(s_parser, byte, [ticks](const catenae::packet& p) {
            catenae::translator{}.feed(s_translator, p, [ticks](const catenae::packet& q) {
                const std::uint32_t stamp = example::midi_clock.stamp(s_clock, ticks);
                static_cast<void>(catenae::midi_queue<64>{}.push(s_queue, catenae::stamped{q, stamp}));
            });
        });
    }

    /// The audio thread's callback: the controls from what is held, then the voice played.
    CATENAE_PROBE_NOINLINE void probe_process(std::uint32_t ticks, stereo& out) noexcept {
        static constexpr stereo silence{};
        controls_from(0);
        catenae::sources<64> src{&example::midi_clock, &s_clock, {&s_queue}, 0u};
        catenae::play(s_voice, s_voice_memory, silence, out, src, ticks, handle,
                      catenae::control<example::midi_carrier, catenae::unit::frequency>(s_held.frequency),
                      catenae::control<example::lfo_filter_t, catenae::unit::frequency>(s_held.cutoff));
    }

} // namespace catenae_probe


int main() {
    catenae_probe::stereo out{};
#if CATENAE_PROBE_STACK
    const std::size_t reset   = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t receive = catenae_probe::high_water([] {
        catenae_probe::probe_receive(0x90u, 0u);
        catenae_probe::probe_receive(0x45u, 0u);
        catenae_probe::probe_receive(0x70u, 0u);
    });
    const std::size_t process = catenae_probe::high_water([&out] { catenae_probe::probe_process(64000u, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK receive %lu\n", static_cast<unsigned long>(receive));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const std::size_t state         = sizeof(catenae::state_of<example::midi_voice_t>);
    const std::size_t configuration = sizeof(catenae_probe::s_voice);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF configuration %lu\n", static_cast<unsigned long>(configuration));
    const bool ok = reset < catenae_probe::paint_bytes && receive < catenae_probe::paint_bytes
                    && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_receive(0x90u, 0u);
    catenae_probe::probe_receive(0x45u, 0u);
    catenae_probe::probe_receive(0x70u, 0u);
    catenae_probe::probe_process(64000u, out);
#endif
    return 0;
}
