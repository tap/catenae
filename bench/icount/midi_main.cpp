/// @file midi_main.cpp
/// @brief The MIDI queue's producer side in the ratchet: a byte through a receive interrupt's path,
/// a translation and a stamp, each a call into the compiled core.
//
// Copyright 2026 Timothy Place
//
// One binary a scenario, chosen by CATENAE_MIDI_KIND; each counts the whole run, every call into
// `catenae` with it, since the parser, the translation and the clock are compiled there and not
// inlined into the caller:
//
//    1  midi_isr_f32       100 rounds of the mixed stream, 36 bytes a round (notes under running
//                          status, a controller, pitch bend, an RPN, clocks inside messages and a
//                          short SysEx): each byte parsed, each packet translated, stamped and
//                          pushed, as a UART's receive interrupt does; then the queue drained and
//                          each item folded into the checksum
//    2  midi_isr_two_f32   the same over F0 01 F6, 36 bytes a round: every third byte, F6, ends a
//                          SysEx and is a message of its own, two packets from one byte, the
//                          interrupt's worst
//    3  midi_translate     the mixed stream's 2,000 packets of the MIDI 1.0 protocol, parsed before
//                          the count, each translated and what it becomes folded
//    4  midi_stamp         2,000 stamps of readings within the latest buffer, 16 ticks apart
//    5  midi_stamp_behind  2,000 stamps of readings taken before the latest buffer began, which
//                          count the frames back by the ceiling
//
// The rows are named `_f32` where the design names them so: the path is integers alone.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"

#ifndef CATENAE_MIDI_KIND
#define CATENAE_MIDI_KIND 1
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
    constexpr std::size_t   k_round     = 36;
    constexpr std::size_t   k_calls     = 2000;
    constexpr std::uint32_t k_frames    = 64;


    /// `hash` with `value`'s bytes folded in, FNV-1a-64.
    template <typename T>
    std::uint64_t fold(std::uint64_t hash, T value) noexcept {
        std::array<unsigned char, sizeof(T)> bytes{};
        std::memcpy(bytes.data(), &value, sizeof(T));
        for (const unsigned char b : bytes) {
            hash ^= b;
            hash *= k_fnv_prime;
        }
        return hash;
    }


    /// The mixed stream's round.
    constexpr std::array<std::uint8_t, k_round> k_mixed = {
        0x90, 60, 100, 0xF8, 64, 90, 67, 0, 0xB0, 74,   64,   0xE0, 0x00, 0x40, 0xF8, 0x7F, 0x7F, 0xB0,
        101,  0,  100, 0,    6,  2,  38, 0, 0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7, 0x80, 60,   64,   0xF8};


#if CATENAE_MIDI_KIND == 2
    /// F0 01 F6, twelve times.
    constexpr std::array<std::uint8_t, k_round> two_round() noexcept {
        std::array<std::uint8_t, k_round> out{};
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = i % 3u == 0u ? std::uint8_t{0xF0} : i % 3u == 1u ? std::uint8_t{0x01} : std::uint8_t{0xF6};
        }
        return out;
    }
#endif

    using queue_t = catenae::midi_queue<64>;

    constexpr catenae::frame_clock k_clock{catenae::frame_clock_design::from_spec({3125u, 6u, k_frames}).value()};

    CATENAE_CONSTINIT catenae::frame_clock_state s_clock{};
#if CATENAE_MIDI_KIND <= 2
    CATENAE_CONSTINIT queue_t::state s_queue{};
    CATENAE_CONSTINIT catenae::byte_parser_state s_parser{};
#endif
#if CATENAE_MIDI_KIND <= 3
    CATENAE_CONSTINIT catenae::translator_state s_translator{};
#endif
    CATENAE_CONSTINIT std::array<catenae::packet, k_calls> s_packets{};


    /// The mixed stream's packets of the MIDI 1.0 protocol, parsed outside the count.
    void parse_packets() noexcept {
        const catenae::byte_parser parser{};
        catenae::byte_parser_state st{};
        std::size_t                count = 0;
        while (count < s_packets.size()) {
            for (const std::uint8_t b : k_mixed) {
                parser.feed(st, b, [&](const catenae::packet& p) {
                    if (count < s_packets.size() && p.message_type() == 2u) {
                        s_packets[count++] = p;
                    }
                });
            }
        }
    }


#if CATENAE_MIDI_KIND <= 2
    constexpr int k_rounds = 100;


    /// The interrupt's path over `round`, `k_rounds` times, the queue drained after each.
    std::uint64_t isr(const std::array<std::uint8_t, k_round>& round) noexcept {
        const catenae::byte_parser parser{};
        const catenae::translator  translator{};
        const queue_t              q{};
        std::uint64_t              hash    = k_fnv_basis;
        std::uint32_t              reading = 1000000u;
        for (int r = 0; r < k_rounds; ++r) {
            for (const std::uint8_t b : round) {
                reading += 521u;
                parser.feed(s_parser, b, [&](const catenae::packet& p) {
                    translator.feed(s_translator, p, [&](const catenae::packet& t) {
                        static_cast<void>(q.push(s_queue, catenae::stamped{t, k_clock.stamp(s_clock, reading)}));
                    });
                });
            }
            for (const catenae::stamped* s = q.front(s_queue); s != nullptr; s = q.front(s_queue)) {
                hash = fold(fold(fold(hash, s->what.words[0]), s->what.words[1]), s->stamp);
                q.pop(s_queue);
            }
        }
        return fold(hash, q.dropped(s_queue));
    }
#endif

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
#if CATENAE_MIDI_KIND == 1
    return isr(k_mixed);
#elif CATENAE_MIDI_KIND == 2
    return isr(two_round());
#elif CATENAE_MIDI_KIND == 3
    const catenae::translator translator{};
    std::uint64_t             hash = k_fnv_basis;
    for (const catenae::packet& p : s_packets) {
        catenae::packet out{};
        if (translator.translate(s_translator, p, out)) {
            hash = fold(fold(hash, out.words[0]), out.words[1]);
        }
    }
    return hash;
#elif CATENAE_MIDI_KIND == 4 || CATENAE_MIDI_KIND == 5
    std::uint64_t hash = k_fnv_basis;
    for (std::uint32_t i = 0; i < k_calls; ++i) {
#if CATENAE_MIDI_KIND == 4
        hash = fold(hash, k_clock.stamp(s_clock, 1000000u + i * 16u));
#else
        hash = fold(hash, k_clock.stamp(s_clock, 1000000u - 1u - i * 521u));
#endif
    }
    return hash;
#else
#error "CATENAE_MIDI_KIND is 1 to 5"
#endif
}


int main() {
    parse_packets();
    // A buffer of 64 frames from frame 64000, its first tick 1,000,000: 33,333.3 ticks long, so
    // kind 4's readings are within it, every 16 ticks, and kind 5's up to 31 buffers before it.
    static_cast<void>(k_clock.begin(s_clock, 1000000u));
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
