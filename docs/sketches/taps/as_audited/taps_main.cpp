/// @file taps_main.cpp
/// The workloads docs/design/taps.md counts, one a binary, chosen at compile time as the
/// ratchet's are: 200 calls of 64 frames, each between tools/probe/call_marker.h's markers.
/// Throwaway. Every workload is float, one channel in unless it says stereo, Hermite unless it
/// says otherwise: tap t at 560 (t + 1) frames and 0.37 of one (no fraction for a truncated
/// read), longest 9600. A glide's workload sets its design before the first call, each gliding
/// tap to 97 frames less over 48000 frames, and lasts past the 12,800 frames counted. The
/// checksum hashes every sample written. TAPS_KIND:
//
//    1  taps8_rest          8 taps at rest, 8 channels out
//    2  taps8_rest_linear   kind 1, linear
//    3  taps8_rest_trunc    kind 1, truncated
//    4  taps8_glide         kind 1, every tap gliding
//    5  taps16_rest         16 taps at rest, 16 channels out
//    6  taps8_mix           kind 1, then catenae::mix<float, 8, 2> at rest: a gain and a pan a tap
//    7  taps8_summed        8 taps at rest summed inside to two channels by the same gains
//    8  taps8_one_glide     kind 1, one tap of the eight gliding
//    9  taps8_rest_stereo   kind 1, stereo in, 16 channels out
//   10  lines8              eight catenae::delay_line<float, 1>, a line each, at kind 1's times
//   11  taps1_rest          one tap at rest
//   12  taps1_glide         one tap gliding
//   13  taps8_rest_bytap    kind 1, the call's frames written and then read tap by tap
//   14  taps8_glide_bytap   kind 4, the same way
//   15  taps16_rest_bytap   kind 5, the same way
//   16  taps8_mix_bytap     kind 6, the same way
//
// Copyright 2026 Timothy Place

#include <array>
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/mix.h"
#include "multitap_sketch.h"

namespace {

    using namespace catenae;

    constexpr std::size_t   k_frames  = 64;
    constexpr int           k_calls   = 200;
    constexpr std::uint32_t k_longest = 9600;

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;

#if TAPS_KIND == 9
    constexpr std::size_t k_ch = 2;
#else
    constexpr std::size_t k_ch = 1;
#endif

#if TAPS_KIND == 5 || TAPS_KIND == 15
    constexpr std::size_t k_taps = 16;
#elif TAPS_KIND == 11 || TAPS_KIND == 12
    constexpr std::size_t k_taps = 1;
#else
    constexpr std::size_t k_taps = 8;
#endif

#if TAPS_KIND == 2
    constexpr delay_read k_read = delay_read::linear;
#elif TAPS_KIND == 3
    constexpr delay_read k_read = delay_read::truncated;
#else
    constexpr delay_read k_read = delay_read::hermite;
#endif

#if TAPS_KIND == 7
    constexpr bool k_summed = true;
#else
    constexpr bool k_summed = false;
#endif

#if TAPS_KIND >= 13
    constexpr std::size_t k_chunk = 64;
#else
    constexpr std::size_t k_chunk = 0;
#endif

#if TAPS_KIND == 6 || TAPS_KIND == 7 || TAPS_KIND == 16
    constexpr std::size_t k_out = 2;
#else
    constexpr std::size_t k_out = k_taps * k_ch;
#endif

    CATENAE_CONSTINIT std::array<float, k_frames * k_ch>          s_in{};
    CATENAE_CONSTINIT std::array<float, k_frames * k_taps * k_ch> s_taps{};
    CATENAE_CONSTINIT std::array<float, k_frames * k_out>         s_out{};

    std::uint32_t g_seed = 12345u;

    void fill() {
        for (auto& v : s_in) {
            g_seed = g_seed * 1664525u + 1013904223u;
            v      = (static_cast<float>(g_seed >> 8) * (1.0f / 8388608.0f) - 1.0f) * 0.5f;
        }
    }

    void mix_in(std::uint64_t& hash, float v) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        for (int i = 0; i < 4; ++i) {
            hash ^= (bits >> (8 * i)) & 0xFFu;
            hash *= 1099511628211ull;
        }
    }

    constexpr float k_fraction = k_read == delay_read::truncated ? 0.0f : 0.37f;

    /// Tap t's gain to output o: a level that falls with the tap and a pan that alternates.
    constexpr float gain_of(std::size_t t, std::size_t o) {
        const float level = 1.0f / static_cast<float>(t + 2u);
        return ((t + o) % 2u == 0u) ? level * 0.75f : level * 0.25f;
    }

    std::array<sketch::tap_time<float>, k_taps> times(std::uint32_t less) {
        std::array<sketch::tap_time<float>, k_taps> t{};
        for (std::size_t i = 0; i < k_taps; ++i) {
            t[i] = {static_cast<std::uint32_t>(560u * (i + 1u)) - less, k_fraction};
        }
        return t;
    }

} // namespace

#if TAPS_KIND == 10
using Line = delay_line<float, 1, k_read>;
CATENAE_CONSTINIT float s_backings[k_taps][k_longest + 3];
Line::state             s_states[k_taps];
#else
using Stage = sketch::multitap<float, k_ch, k_taps, k_read, k_summed, k_chunk>;
CATENAE_CONSTINIT float s_backing[(k_longest + 3 + 63) * k_ch];
Stage::state            s_state;
#endif

int main() {
    std::uint64_t hash = k_fnv_basis;
#if TAPS_KIND == 10
    const auto                   at = times(0);
    std::array<Line, k_taps>*    lines = nullptr;
    static std::array<Line, k_taps> s_lines = {
        Line(delay_line_design<float, k_read>::from_spec({at[0].frames, k_fraction, k_longest, 0}).value()),
        Line(delay_line_design<float, k_read>::from_spec({at[1].frames, k_fraction, k_longest, 0}).value()),
        Line(delay_line_design<float, k_read>::from_spec({at[2].frames, k_fraction, k_longest, 0}).value()),
        Line(delay_line_design<float, k_read>::from_spec({at[3].frames, k_fraction, k_longest, 0}).value()),
        Line(delay_line_design<float, k_read>::from_spec({at[4].frames, k_fraction, k_longest, 0}).value()),
        Line(delay_line_design<float, k_read>::from_spec({at[5].frames, k_fraction, k_longest, 0}).value()),
        Line(delay_line_design<float, k_read>::from_spec({at[6].frames, k_fraction, k_longest, 0}).value()),
        Line(delay_line_design<float, k_read>::from_spec({at[7].frames, k_fraction, k_longest, 0}).value())};
    lines = &s_lines;
    no_workspace ws{};
    for (std::size_t t = 0; t < k_taps; ++t) {
        (*lines)[t].reset(s_states[t], span<float>(s_backings[t], (*lines)[t].backing_size()));
    }
#else
    sketch::multitap_gains<float, k_taps> gains{};
    for (std::size_t t = 0; t < k_taps; ++t) {
        gains.gains[t] = {gain_of(t, 0), gain_of(t, 1)};
    }
    Stage stage(sketch::multitap_design<float, k_taps>::make(times(0), k_longest, 48000), gains);
    stage.reset(s_state, span<float>(s_backing, stage.backing_size()));
#if TAPS_KIND == 4 || TAPS_KIND == 12 || TAPS_KIND == 14
    stage.set_design(sketch::multitap_design<float, k_taps>::make(times(97), k_longest, 48000));
#elif TAPS_KIND == 8
    auto moved = times(0);
    moved[3].frames -= 97u;
    stage.set_design(sketch::multitap_design<float, k_taps>::make(moved, k_longest, 48000));
#endif
#if TAPS_KIND == 6 || TAPS_KIND == 16
    mix_design<float, 8, 2> panned{};
    for (std::size_t o = 0; o < 2; ++o) {
        for (std::size_t t = 0; t < k_taps; ++t) {
            panned.matrix[(o * k_taps) + t] = gain_of(t, o);
        }
    }
    const mix<float, 8, 2>          mixer(panned);
    static mix<float, 8, 2>::state mixed{};
    no_workspace                    ws{};
    mixer.reset(mixed);
#endif
#endif
    for (int call = 0; call < k_calls; ++call) {
        fill();
        catenae_call_begin();
#if TAPS_KIND == 10
        for (std::size_t t = 0; t < k_taps; ++t) {
            // Each line's output is a channel of its own: frame-major planes, hashed below.
            (*lines)[t].run(s_states[t], ws, span<const float>(s_in),
                            span<float>(s_out.data() + (t * k_frames), k_frames));
        }
#elif TAPS_KIND == 6 || TAPS_KIND == 16
        stage.run(s_state, span<const float>(s_in), span<float>(s_taps));
        mixer.run(mixed, ws, span<const float>(s_taps), span<float>(s_out));
#else
        stage.run(s_state, span<const float>(s_in), span<float>(s_out));
#endif
        catenae_call_end();
        for (const float v : s_out) {
            mix_in(hash, v);
        }
    }
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
