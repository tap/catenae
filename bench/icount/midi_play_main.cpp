/// @file midi_play_main.cpp
/// @brief `play` in the ratchet: the voice played from a MIDI queue with none, 1 and 16 packets a
/// call, beside the same calls split by hand.
//
// Copyright 2026 Timothy Place
//
// One binary a scenario, chosen by CATENAE_MIDI_PLAY_KIND. Each runs 200 calls of 64 frames of
// stereo float noise through the voice, a ramped `gain<float, 2>` then the LFO example's filter,
// `svf<float, 2, 1, frequency>`, its cutoff a control that moves each call, and folds every value
// written into the checksum. Where a call has packets, each is a controller pushed into a queue of
// 32 before the call, stamped a buffer before its frame, and sets the gain's level from its value:
//
//    1  midi_play_process_f32   the voice by process(), no queue
//    2  midi_play_none_f32      by play(), one queue, no packet
//    3  midi_play_1_f32         one packet a call, at frame 32
//    4  midi_play_split_1_f32   kind 3's packets taken from the queue and its calls split by hand
//                               at the same frames: kind 3's checksum
//    5  midi_play_16_f32        sixteen a call, every fourth frame from 2
//    6  midi_play_split_16_f32  kind 5's by hand: kind 5's checksum
//
// The hand split pushes and takes the same packets, so a row's difference to its split is the
// helper's own: the clock published, the entry's checks, each queue's front and the late count.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"
#include "lfo_sweep.h"

#ifndef CATENAE_MIDI_PLAY_KIND
#define CATENAE_MIDI_PLAY_KIND 1
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
    constexpr std::size_t   k_frames    = 64;
    constexpr int           k_calls     = 200;
    constexpr std::size_t   k_capacity  = 32;


    /// `hash` with `word` folded in, FNV-1a-64 a word at a time.
    std::uint64_t fold(std::uint64_t hash, std::uint32_t word) noexcept {
        return (hash ^ word) * k_fnv_prime;
    }


#if CATENAE_MIDI_PLAY_KIND == 3 || CATENAE_MIDI_PLAY_KIND == 4
    constexpr std::array<std::uint32_t, 1> k_at = {32};
#elif CATENAE_MIDI_PLAY_KIND == 5 || CATENAE_MIDI_PLAY_KIND == 6
    constexpr std::array<std::uint32_t, 16> k_at = {2, 6, 10, 14, 18, 22, 26, 30, 34, 38, 42, 46, 50, 54, 58, 62};
#elif CATENAE_MIDI_PLAY_KIND >= 1 && CATENAE_MIDI_PLAY_KIND <= 2
    constexpr std::array<std::uint32_t, 0> k_at = {};
#else
#error "CATENAE_MIDI_PLAY_KIND is 1 to 6"
#endif

    using voice_gain = catenae::gain<float, 2>;
    using voice_t    = decltype(voice_gain{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter);
    using queue_t    = catenae::midi_queue<k_capacity>;

    constexpr catenae::frame_clock k_clock{catenae::frame_clock_design::from_spec({3125u, 6u, k_frames}).value()};

    voice_t                         s_voice = voice_gain{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter;
    catenae::memory_of<voice_t>     s_memory;
    std::array<float, k_frames * 2> s_in;
    std::array<float, k_frames * 2> s_out;
    std::array<float, k_frames>     s_cutoff;
    CATENAE_CONSTINIT catenae::frame_clock_state s_clock{};
    CATENAE_CONSTINIT queue_t::state s_queue{};


#if CATENAE_MIDI_PLAY_KIND != 1
    /// The gain's level from a controller's value, its top 24 bits.
    void set_level(std::uint32_t value) noexcept {
        const float level = static_cast<float>(value >> 8u) * (1.0f / 16777216.0f);
        catenae::apply_design<voice_gain>(s_voice, s_voice.stage<voice_gain>().design().with_level(level));
    }
#endif


    /// The value of the call's `i`th packet.
    std::uint32_t value_at(int call, std::size_t i) noexcept {
        return 0x40000000u + (static_cast<std::uint32_t>(call) * 0x00100000u)
               + (static_cast<std::uint32_t>(i) * 0x01000000u);
    }


    /// The call's input and cutoff.
    void fill(int call) noexcept {
        std::uint32_t x = 0x9E3779B9u * static_cast<std::uint32_t>(call + 1);
        for (float& v : s_in) {
            x = (x * 1664525u) + 1013904223u;
            v = static_cast<float>(static_cast<std::int32_t>(x)) * (1.0f / 4294967296.0f);
        }
        for (std::size_t i = 0; i < k_frames; ++i) {
            s_cutoff[i] = 0.05f + (0.001f * static_cast<float>((static_cast<std::size_t>(call) + i) % 64u));
        }
    }


    /// The call's packets, each stamped a buffer before its frame.
    void push(int call) noexcept {
        const std::uint32_t first = static_cast<std::uint32_t>(call) * static_cast<std::uint32_t>(k_frames);
        std::size_t         i     = 0;
        for (const std::uint32_t at : k_at) {
            const catenae::packet p{{0x40B00700u, value_at(call, i), 0u, 0u}};
            static_cast<void>(
                queue_t{}.push(s_queue, catenae::stamped{p, first + at - static_cast<std::uint32_t>(k_frames)}));
            ++i;
        }
    }


    using cutoff =
        catenae::control_view<example::lfo_filter_t, catenae::unit::frequency, float, catenae::dynamic_extent>;

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
    s_voice.reset(s_memory.state);
    catenae::sources<k_capacity> src{&k_clock, &s_clock, {&s_queue}, 0u};
    static_cast<void>(src);
    for (int call = 0; call < k_calls; ++call) {
        fill(call);
        push(call);
#if CATENAE_MIDI_PLAY_KIND == 1
        s_voice.process(s_memory, s_in, s_out,
                        catenae::control<example::lfo_filter_t, catenae::unit::frequency>(s_cutoff));
#elif CATENAE_MIDI_PLAY_KIND == 2 || CATENAE_MIDI_PLAY_KIND == 3 || CATENAE_MIDI_PLAY_KIND == 5
        // The reading is the buffer's first tick, so the clock counts its frames from 0 as the stamps do.
        const auto ticks = static_cast<std::uint32_t>((static_cast<std::uint64_t>(call) * k_frames * 3125u) / 6u);
        catenae::play(
            s_voice, s_memory, s_in, s_out, src, ticks,
            [](const catenae::packet& p, std::size_t) { set_level(p.words[1]); },
            catenae::control<example::lfo_filter_t, catenae::unit::frequency>(s_cutoff));
#else
        // By hand: each packet taken from the queue at its frame, the calls cut there.
        std::size_t done = 0;
        for (std::size_t i = 0; i <= k_at.size(); ++i) {
            const std::size_t at = i < k_at.size() ? k_at[i] : k_frames;
            static_cast<void>(s_voice.process(s_memory.state, s_memory.workspace,
                                              catenae::span<const float>(s_in).subspan(done * 2u, (at - done) * 2u),
                                              catenae::span<float>(s_out).subspan(done * 2u, (at - done) * 2u),
                                              cutoff(catenae::span<const float>(s_cutoff).subspan(done, at - done))));
            done = at;
            if (i < k_at.size()) {
                const catenae::stamped* s = queue_t{}.front(s_queue);
                if (s != nullptr) {
                    set_level(s->what.words[1]);
                    queue_t{}.pop(s_queue);
                }
            }
        }
#endif
        for (const float v : s_out) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &v, sizeof bits);
            hash = fold(hash, bits);
        }
    }
    return fold(hash, src.late);
}


int main() {
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
