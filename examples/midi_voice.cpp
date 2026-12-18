/// @file midi_voice.cpp
/// @brief The voice of midi_voice.h played from its phrase: each byte parsed, translated into the
/// MIDI 2.0 protocol, stamped and pushed as it arrives, and each callback played by `play`, whose
/// handler sets the level and writes the controls from the packet's frame on; every message lands
/// a callback after its last byte, to the frame (guide: A voice from MIDI).
//
// Copyright 2026 Timothy Place
//
// On a board the bytes arrive in the UART's receive interrupt while a callback runs
// (tests/bare_metal/uart.cpp). Here they arrive on the same thread between callbacks, each read
// with the counter's value at its frame, which is what the clock stamps whichever thread reads it.

#include "midi_voice.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "catenae/compiler.h"
#include "catenae/midi.h"
#include "catenae/play.h"
#include "flush_to_zero.h"

namespace {

    constexpr std::size_t callback_frames = 64;
    using stereo                          = std::array<float, callback_frames * 2>;
    using control                         = std::array<float, callback_frames>;

    // ANCHOR: memory
    /// The voice and the two chains that make its controls, copies whose designs the handler sets;
    /// the memory of each, the frame clock's state and the queue's, static.
    example::midi_voice_t      s_voice      = example::midi_voice;
    example::midi_pitch_t      s_pitch      = example::midi_pitch;
    example::midi_brightness_t s_brightness = example::midi_brightness;

    CATENAE_CONSTINIT catenae::memory_of<example::midi_voice_t> s_voice_memory{};
    CATENAE_CONSTINIT catenae::memory_of<example::midi_pitch_t> s_pitch_memory{};
    CATENAE_CONSTINIT catenae::memory_of<example::midi_brightness_t> s_brightness_memory{};
    CATENAE_CONSTINIT catenae::frame_clock_state s_clock{};
    CATENAE_CONSTINIT catenae::midi_queue<64>::state s_queue{};
    // ANCHOR_END: memory

    // ANCHOR: receive
    /// The producer's side: the parser's state and the translation's, and each byte as it arrives,
    /// with the counter's reading then. A packet the queue has no room for is dropped and counted.
    CATENAE_CONSTINIT catenae::byte_parser_state s_parser{};
    CATENAE_CONSTINIT catenae::translator_state s_translator{};

    void receive(std::uint8_t byte, std::uint32_t ticks) noexcept {
        catenae::byte_parser{}.feed(s_parser, byte, [ticks](const catenae::packet& p) {
            catenae::translator{}.feed(s_translator, p, [ticks](const catenae::packet& q) {
                const std::uint32_t stamp = example::midi_clock.stamp(s_clock, ticks);
                static_cast<void>(catenae::midi_queue<64>{}.push(s_queue, catenae::stamped{q, stamp}));
            });
        });
    }
    // ANCHOR_END: receive

    // ANCHOR: held
    /// What the handler holds between packets: the note sounding, or -1, the bend and the
    /// controller as floats; and the call's controls, which it writes from a packet's frame on.
    struct held {
        int     note       = -1;
        float   bend       = 0.0f;
        float   brightness = 0.5f;
        control bend_in{};
        control brightness_in{};
        control frequency{};
        control cutoff{};
    };

    held s_held{};

    /// The controls from `frame` to the call's end: the bend and the controller held there, through
    /// the chains that make the carrier's frequency and the filter's cutoff.
    void controls_from(std::size_t frame) noexcept {
        const std::size_t count = callback_frames - frame;
        for (std::size_t i = frame; i < callback_frames; ++i) {
            s_held.bend_in[i]       = s_held.bend;
            s_held.brightness_in[i] = s_held.brightness;
        }
        static_cast<void>(s_pitch.process(s_pitch_memory,
                                          catenae::span<const float>(s_held.bend_in).subspan(frame, count),
                                          catenae::span<float>(s_held.frequency).subspan(frame, count)));
        static_cast<void>(s_brightness.process(s_brightness_memory,
                                               catenae::span<const float>(s_held.brightness_in).subspan(frame, count),
                                               catenae::span<float>(s_held.cutoff).subspan(frame, count)));
    }
    // ANCHOR_END: held

    /// A packet applied, for the checks: where `play` applied it, from the call's start, and what
    /// it was.
    struct applied {
        std::uint32_t frame;
        std::uint32_t word;
    };

    std::array<applied, 64> s_log{};
    std::size_t             s_logged = 0;
    std::uint32_t           s_first  = 0; // the call's first frame, from the phrase's start

    // ANCHOR: handle
    /// The handler: a MIDI 2.0 channel voice message (message type 4) at the frame of the call it
    /// falls on. A Note On opens the level at its velocity and sets the note; its Note Off closes
    /// it; pitch bend and controller 74 set what the controls are made from. Each writes the
    /// controls from its frame on.
    void handle(const catenae::packet& p, std::size_t frame) noexcept {
        if (s_logged < s_log.size()) {
            s_log[s_logged++] = applied{s_first + static_cast<std::uint32_t>(frame), p.words[0]};
        }
        if (p.message_type() != 4u) {
            return;
        }
        const std::uint32_t status = (p.words[0] >> 20u) & 0xFu;
        const auto          index  = static_cast<int>((p.words[0] >> 8u) & 0x7Fu);
        if (status == 0x9u) {
            const float velocity = static_cast<float>(p.words[1] >> 16u) * (1.0f / 65536.0f);
            s_held.note          = index;
            catenae::apply_design<example::midi_level>(s_voice, catenae::gain_design<float>{velocity, 96});
            catenae::apply_design<catenae::offset<float, 1>>(
                s_pitch, catenae::offset_design<float>{(static_cast<float>(index - 69) / 12.0f) - 5.7693872f});
        }
        else if (status == 0x8u && index == s_held.note) {
            s_held.note = -1;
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
    // ANCHOR_END: handle

    // ANCHOR: callback
    /// A callback of 64 frames: the controls from what is held, then the voice played, `handle`
    /// called at each packet due in it. `ticks` is the counter's reading as the callback starts.
    std::uint32_t s_late = 0;

    void callback(std::uint32_t ticks, stereo& out) noexcept {
        static constexpr stereo silence{};
        controls_from(0);
        catenae::sources<64> src{&example::midi_clock, &s_clock, {&s_queue}, 0u};
        catenae::play(s_voice, s_voice_memory, silence, out, src, ticks, handle,
                      catenae::control<example::midi_carrier, catenae::unit::frequency>(s_held.frequency),
                      catenae::control<example::lfo_filter_t, catenae::unit::frequency>(s_held.cutoff));
        s_late += src.late;
    }
    // ANCHOR_END: callback

    /// The message a packet's first word carries, for the table: its status and first data byte.
    const char* named(std::uint32_t word) noexcept {
        switch ((word >> 20u) & 0xFu) {
        case 0x8u:
            return "Note Off";
        case 0x9u:
            return "Note On";
        case 0xBu:
            return "controller";
        case 0xEu:
            return "pitch bend";
        default:
            return "other";
        }
    }

} // namespace


int main() {
#if CATENAE_FLUSH_TO_ZERO
    example::flush_subnormals_on_this_thread(); // the audio thread's, before its first callback (AOU-008)
#endif
    s_voice.reset(s_voice_memory.state);
    s_pitch.reset(s_pitch_memory.state);
    s_brightness.reset(s_brightness_memory.state);

    // Each callback: the bytes that arrived while the one before ran, then this one. A byte's
    // reading is 1000 ticks a frame, so the clock stamps it with its frame.
    constexpr std::size_t calls = 60000 / callback_frames + 1;
    stereo                out{};
    std::size_t           next      = 0;
    bool                  sounded   = false;
    double                last_freq = 0.0;
    std::array<double, 8> pitches{};
    std::size_t           heard = 0;
    for (std::size_t call = 0; call < calls; ++call) {
        s_first = static_cast<std::uint32_t>(call * callback_frames);
        while (next < example::midi_phrase.size() && example::midi_phrase[next].frame < s_first) {
            receive(example::midi_phrase[next].value, example::midi_phrase[next].frame * 1000u);
            ++next;
        }
        callback(s_first * 1000u, out);
        for (const float v : out) {
            sounded = sounded || std::fabs(v) > 0.0f;
        }
        const double hz = static_cast<double>(s_held.frequency[callback_frames - 1]) * 24000.0;
        if (std::fabs(hz - last_freq) > 0.01 && heard < pitches.size() && s_held.note >= 0) {
            pitches[heard++] = hz;
        }
        last_freq = hz;
    }

    // Each message applied 64 frames, a callback, after the frame of its last byte.
    std::printf("A voice from MIDI: 1.25 s of a phrase of %zu bytes, a callback of %zu frames\n\n",
                example::midi_phrase.size(), callback_frames);
    std::printf("  %-11s  %8s  %8s  %6s\n", "message", "last byte", "applied", "after");
    std::array<std::uint32_t, 64> ends{};
    std::size_t                   messages = 0;
    {
        catenae::byte_parser_state parser{};
        for (const example::midi_byte& b : example::midi_phrase) {
            catenae::byte_parser{}.feed(parser, b.value, [&](const catenae::packet&) {
                if (messages < ends.size()) {
                    ends[messages++] = b.frame;
                }
            });
        }
    }
    bool on_time = s_logged == messages;
    for (std::size_t i = 0; i < s_logged && i < messages; ++i) {
        const std::uint32_t after = s_log[i].frame - ends[i];
        on_time                   = on_time && after == 64u;
        std::printf("  %-11s  %8u  %8u  %6u\n", named(s_log[i].word), static_cast<unsigned>(ends[i]),
                    static_cast<unsigned>(s_log[i].frame), static_cast<unsigned>(after));
    }

    // The carrier's frequency at the end of each callback where it changed with a note sounding:
    // A3, C4, E4 and A4, then the bend's steps up to two semitones above A4, against equal
    // temperament's.
    std::array<double, 8>    wanted{};
    const std::array<int, 4> notes = {57, 60, 64, 69};
    for (std::size_t i = 0; i < 4; ++i) {
        wanted[i]     = 440.0 * std::pow(2.0, static_cast<double>(notes[i] - 69) / 12.0);
        wanted[i + 4] = 440.0 * std::pow(2.0, static_cast<double>(i + 1) / 24.0);
    }
    double worst = heard == wanted.size() ? 0.0 : 100.0;
    std::printf("\n  the carrier's frequencies, Hz:");
    for (std::size_t i = 0; i < heard; ++i) {
        std::printf(" %.2f", pitches[i]);
        worst = std::fmax(worst, std::fabs(1200.0 * std::log2(pitches[i] / wanted[i])));
    }
    std::printf("\n  the largest error against equal temperament: %.3f cents\n", worst);
    const bool pitched = worst < 0.05;

    const std::uint32_t dropped = catenae::midi_queue<64>{}.dropped(s_queue);
    std::printf("  %zu packets, %u dropped, %u late; every one %s\n", s_logged, static_cast<unsigned>(dropped),
                static_cast<unsigned>(s_late), on_time ? "64 frames after its last byte" : "NOT ON TIME");
    const bool ok = on_time && pitched && sounded && dropped == 0u && s_late == 0u;
    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
