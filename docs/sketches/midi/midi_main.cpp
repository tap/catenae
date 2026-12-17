/// @file midi_main.cpp
/// The workloads docs/design/midi.md counts, one a binary, chosen at compile time as the
/// ratchet's are: 200 calls, each between tools/probe/call_marker.h's markers. Throwaway. A call
/// is one byte, one packet or one stamp where the kind says so, and otherwise a chain's call of
/// 64 frames: the voice, a ramped `gain<float, 2>` then `svf<float, 2, 1, frequency>` (the LFO
/// example's filter), its cutoff a control. MIDI_KIND:
//
//    1  parse_note            the parser, one byte a call, of a mixed stream (notes under running
//                             status, controllers, pitch bend, an RPN, clocks, a short SysEx)
//    2  parse_sysex           the parser, one byte a call, of one long SysEx
//    3  translate             the translation, one MIDI 1.0 packet a call, of the mixed stream's
//    4  parse_translate_push  what a UART's receive interrupt does with one byte: parse it, and
//                             for each packet, translate, stamp and push (the mixed stream)
//    5  stamp                 the frame clock's stamp alone, a call
//    6  voice                 the voice's call, process() bare
//    7  voice_play0           the same by play(), one queue, no packet
//    8  voice_play1           one packet due in each call, a controller at frame 32
//    9  voice_play4           four, at frames 8, 24, 40 and 56
//   10  voice_play16          sixteen, every fourth frame from 2
//   11  voice_split1          kind 8's calls split by hand at the same frames, the same designs set
//   12  voice_split4          kind 9's
//   13  voice_split16         kind 10's
//   14  drain_empty2          kind 7 with two queues, both empty
//   15  voice_play1_noop      kind 8, its handler setting nothing
//   16  voice_play4_noop      kind 9's
//   17  voice_play16_noop     kind 10's
//   18  voice_split1_noop     kind 11, no design set: the split's own price
//   19  voice_split4_noop     kind 12's
//   20  voice_split16_noop    kind 13's
//   21  stamp_behind          the stamp of a reading taken before the latest buffer began, which
//                             counts the frames back by `frames_until`
//   22  parse_two_push        kind 4 over F0 01 F6 repeated, so every third byte, F6, ends a
//                             SysEx and is a message of its own: two packets translated, stamped
//                             and pushed by one byte, the receive interrupt's worst
//
// Copyright 2026 Timothy Place

#include <array>
#include <cinttypes>
#include <cstdint>
#include <cstdio>

#include "call_marker.h"
#include "catenae/gain.h"
#include "lfo_sweep.h"
#include "midi_sketch.h"

namespace {

constexpr int           k_calls     = 200;
constexpr std::size_t   k_frames    = 64;
constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

void mix_in(std::uint64_t& hash, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) {
        hash = (hash ^ ((v >> (8 * i)) & 0xFFu)) * k_fnv_prime;
    }
}

/// The mixed stream: notes under running status, a controller, pitch bend, an RPN, clocks inside
/// messages, a short SysEx, repeated to 200 bytes.
std::array<std::uint8_t, k_calls> mixed_stream() {
    static constexpr std::uint8_t pattern[] = {
        0x90, 60, 100, 0xF8, 64, 90, 67, 0,   0xB0, 74, 64, 0xE0, 0x00, 0x40, 0xF8, 0x7F, 0x7F,
        0xB0, 101, 0, 100, 0, 6, 2, 38, 0, 0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7, 0x80, 60, 64, 0xF8};
    std::array<std::uint8_t, k_calls> out{};
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i] = pattern[i % sizeof(pattern)];
    }
    return out;
}

std::array<std::uint8_t, k_calls> sysex_stream() {
    std::array<std::uint8_t, k_calls> out{};
    out[0] = 0xF0;
    for (std::size_t i = 1; i + 1 < out.size(); ++i) {
        out[i] = static_cast<std::uint8_t>(i & 0x7Fu);
    }
    out[out.size() - 1] = 0xF7;
    return out;
}

using voice_gain = catenae::gain<float, 2>;
using voice_t    = decltype(voice_gain{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter);

voice_t                         s_voice = voice_gain{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter;
catenae::memory_of<voice_t>     s_memory{};
std::array<float, k_frames * 2> s_in{};
std::array<float, k_frames * 2> s_out{};
std::array<float, k_frames>     s_cutoff{};

constexpr std::size_t                 k_cap = 32;
sketch::midi_queue<k_cap>::state      s_q0{};
sketch::midi_queue<k_cap>::state      s_q1{};
sketch::frame_clock_state             s_clock{};
sketch::byte_parser_state             s_parser{};
sketch::translator_state              s_translator{};
volatile std::uint32_t                s_seen = 0;

#if MIDI_KIND == 8 || MIDI_KIND == 11 || MIDI_KIND == 15 || MIDI_KIND == 18
constexpr std::array<std::uint32_t, 1> k_at = {32};
#elif MIDI_KIND == 9 || MIDI_KIND == 12 || MIDI_KIND == 16 || MIDI_KIND == 19
constexpr std::array<std::uint32_t, 4> k_at = {8, 24, 40, 56};
#elif MIDI_KIND == 10 || MIDI_KIND == 13 || MIDI_KIND == 17 || MIDI_KIND == 20
constexpr std::array<std::uint32_t, 16> k_at = {2, 6, 10, 14, 18, 22, 26, 30, 34, 38, 42, 46, 50, 54, 58, 62};
#else
constexpr std::array<std::uint32_t, 0> k_at = {};
#endif

/// A packet's level for the gain, from a controller's 32 bits.
float level_of(std::uint32_t value) {
    return static_cast<float>(value >> 8) * (1.0f / 16777216.0f);
}

void set_level(std::uint32_t value) {
    catenae::apply_design<0>(s_voice, s_voice.stage<0>().design().with_level(level_of(value)));
}

std::uint32_t value_at(int call, std::size_t i) {
    return 0x40000000u + static_cast<std::uint32_t>(call) * 0x00100000u + static_cast<std::uint32_t>(i) * 0x01000000u;
}

void fill(int call) {
    std::uint32_t x = 0x9E3779B9u * static_cast<std::uint32_t>(call + 1);
    for (float& v : s_in) {
        x = x * 1664525u + 1013904223u;
        v = static_cast<float>(static_cast<std::int32_t>(x)) * (1.0f / 4294967296.0f);
    }
    for (std::size_t i = 0; i < k_frames; ++i) {
        s_cutoff[i] = 0.05f + 0.001f * static_cast<float>((static_cast<std::size_t>(call) + i) % 64u);
    }
}

} // namespace

int main() {
    std::uint64_t hash = k_fnv_basis;
    const sketch::byte_parser parser{};
    const sketch::translator  translator{};
    const sketch::frame_clock clock{sketch::frame_clock::from_spec({3125u, 6u, k_frames}).value()};
    const sketch::midi_queue<k_cap> q{};
    s_voice.reset(s_memory.state);
#if MIDI_KIND == 14
    sketch::sources<k_cap, k_cap> src{&clock, &s_clock, {&s_q0, &s_q1}, 0u};
#else
    sketch::sources<k_cap> src{&clock, &s_clock, {&s_q0}, 0u};
#endif
    static_cast<void>(src);
    auto sink = [&](const sketch::packet& p) { mix_in(hash, p.words[0]); mix_in(hash, p.words[1]); };
#if MIDI_KIND == 1 || MIDI_KIND == 3 || MIDI_KIND == 4
    const auto bytes = mixed_stream();
#elif MIDI_KIND == 22
    std::array<std::uint8_t, k_calls> bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        bytes[i] = i % 3u == 0u ? 0xF0u : i % 3u == 1u ? 0x01u : 0xF6u;
    }
#elif MIDI_KIND == 2
    const auto bytes = sysex_stream();
#endif
#if MIDI_KIND == 3
    // The mixed stream's packets, parsed outside the count.
    std::array<sketch::packet, k_calls> packets{};
    std::size_t                         count = 0;
    for (int round = 0; count < packets.size(); ++round) {
        for (const std::uint8_t b : bytes) {
            parser.feed(s_parser, b, [&](const sketch::packet& p) {
                if (count < packets.size() && p.message_type() == 2u) {
                    packets[count++] = p;
                }
            });
        }
    }
#endif
#if MIDI_KIND == 4 || MIDI_KIND == 5 || MIDI_KIND == 22
    clock.begin(s_clock, 1000u);
#elif MIDI_KIND == 21
    clock.begin(s_clock, 1000000u);
#endif
    for (int call = 0; call < k_calls; ++call) {
        fill(call);
#if MIDI_KIND >= 7 && MIDI_KIND <= 10 || MIDI_KIND == 14 || (MIDI_KIND >= 15 && MIDI_KIND <= 17)
        // Each packet stamped a buffer before its frame, pushed before the call.
        const std::uint32_t first = static_cast<std::uint32_t>(call) * k_frames;
        for (std::size_t i = 0; i < k_at.size(); ++i) {
            q.push(s_q0, sketch::stamped{sketch::packet{{0x40B00700u, value_at(call, i), 0u, 0u}},
                                         first + k_at[i] - static_cast<std::uint32_t>(k_frames)});
        }
#endif
        catenae_call_begin();
#if MIDI_KIND == 1 || MIDI_KIND == 2
        parser.feed(s_parser, bytes[static_cast<std::size_t>(call)], sink);
#elif MIDI_KIND == 3
        translator.feed(s_translator, packets[static_cast<std::size_t>(call)], sink);
#elif MIDI_KIND == 4 || MIDI_KIND == 22
        parser.feed(s_parser, bytes[static_cast<std::size_t>(call)], [&](const sketch::packet& p) {
            translator.feed(s_translator, p, [&](const sketch::packet& t) {
                const std::uint32_t at = clock.stamp(s_clock, 2000u + static_cast<std::uint32_t>(call) * 521u);
                q.push(s_q0, sketch::stamped{t, at});
            });
        });
#elif MIDI_KIND == 5
        mix_in(hash, clock.stamp(s_clock, 2000u + static_cast<std::uint32_t>(call) * 521u));
#elif MIDI_KIND == 21
        mix_in(hash, clock.stamp(s_clock, 1000000u - 1u - static_cast<std::uint32_t>(call) * 521u));
#elif MIDI_KIND == 6
        static_cast<void>(s_voice.process(s_memory, s_in, s_out,
                                          catenae::control<example::lfo_filter_t, catenae::unit::frequency>(s_cutoff)));
#elif (MIDI_KIND >= 7 && MIDI_KIND <= 10) || (MIDI_KIND >= 15 && MIDI_KIND <= 17)
        sketch::play(s_voice, s_memory.state, s_memory.workspace, catenae::span<const float>(s_in),
                     catenae::span<float>(s_out), src, 0u,
                     [](const sketch::packet& p, std::size_t) {
#if MIDI_KIND <= 10
                         set_level(p.words[1]);
#else
                         s_seen = s_seen + p.words[1];
#endif
                     },
                     catenae::control<example::lfo_filter_t, catenae::unit::frequency>(s_cutoff));
#elif MIDI_KIND == 14
        sketch::play(s_voice, s_memory.state, s_memory.workspace, catenae::span<const float>(s_in),
                     catenae::span<float>(s_out), src, 0u, [](const sketch::packet& p, std::size_t) { set_level(p.words[1]); },
                     catenae::control<example::lfo_filter_t, catenae::unit::frequency>(s_cutoff));
#elif (MIDI_KIND >= 11 && MIDI_KIND <= 13) || (MIDI_KIND >= 18 && MIDI_KIND <= 20)
        std::size_t done = 0;
        for (std::size_t i = 0; i <= k_at.size(); ++i) {
            const std::size_t at = i < k_at.size() ? k_at[i] : k_frames;
            static_cast<void>(s_voice.process(s_memory.state, s_memory.workspace,
                                              catenae::span<const float>(s_in).subspan(done * 2, (at - done) * 2),
                                              catenae::span<float>(s_out).subspan(done * 2, (at - done) * 2),
                                              catenae::control<example::lfo_filter_t, catenae::unit::frequency>(
                                                  catenae::span<const float>(s_cutoff).subspan(done, at - done))));
            done = at;
            if (i < k_at.size()) {
#if MIDI_KIND <= 13
                set_level(value_at(call, i));
#else
                s_seen = s_seen + value_at(call, i);
#endif
            }
        }
#endif
        catenae_call_end();
#if MIDI_KIND == 4 || MIDI_KIND == 22
        while (const sketch::stamped* s = q.front(s_q0)) {
            mix_in(hash, s->what.words[0]);
            mix_in(hash, s->what.words[1]);
            mix_in(hash, s->stamp);
            q.pop(s_q0);
        }
#endif
#if MIDI_KIND >= 6 && MIDI_KIND <= 20
        for (const float v : s_out) {
            std::uint32_t bits;
            static_assert(sizeof bits == sizeof v, "a float is 32 bits");
            __builtin_memcpy(&bits, &v, sizeof bits);
            mix_in(hash, bits);
        }
#endif
    }
    const auto high = static_cast<std::uint32_t>(hash >> 32);
    const auto low  = static_cast<std::uint32_t>(hash & 0xFFFFFFFFu);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
