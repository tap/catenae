/// @file taps_main.cpp
/// The workloads docs/design/taps.md counts, one a binary, chosen at compile time as the
/// ratchet's are and built as the ratchet builds a header stage's workload, at the compiler's
/// default fp contraction: 200 calls of 64 frames, each between tools/probe/call_marker.h's
/// markers, after 157 calls that are not counted and fill the line. Throwaway. Every workload is
/// float: tap t at 560 (t + 1) frames and 0.37 of one (no fraction for a truncated read), a longest
/// time of 9600 frames, a chunk of 64. The checksum hashes every sample of the counted calls.
///
///   TAPS_TAPS    the taps                       TAPS_READ    0 truncated, 1 linear, 2 Hermite
///   TAPS_CH      the channels in                TAPS_BY_TAP  0 frame by frame, 1 tap by tap
///   TAPS_SHAPE   0  rest        every tap at rest, TAPS_TAPS x TAPS_CH channels out
///                1  glide       every tap gliding to 97 frames less over 48000 frames, its design
///                               set once the line is full; the glide lasts past the frames counted
///                2  one_glide   the fourth tap alone gliding so
///                3  retime      a design before every call that gives every tap a new time, 97
///                               frames less and back, each taken up inside the count
///                4  mix         rest, then catenae::mix<float, 8, 2> at rest: a gain and a pan a tap
///                5  summed      the taps at rest summed inside to two channels by the same gains
///                6  lines       eight catenae::delay_line<float, 1>, a line each, at the same times
///                7  design      a call is one design of eight taps made from its spec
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
    constexpr int           k_fill    = 157;
    constexpr int           k_calls   = 200;
    constexpr std::uint32_t k_longest = 9600;
    constexpr std::uint32_t k_glide   = 48000;

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;

    constexpr std::size_t k_ch     = TAPS_CH;
    constexpr std::size_t k_taps   = TAPS_TAPS;
    constexpr delay_read  k_read   = TAPS_READ == 0 ? delay_read::truncated
                                     : TAPS_READ == 1 ? delay_read::linear
                                                      : delay_read::hermite;
    constexpr bool        k_by_tap = TAPS_BY_TAP != 0;
    constexpr bool        k_summed = TAPS_SHAPE == 5;
    constexpr std::size_t k_out    = (TAPS_SHAPE == 4 || TAPS_SHAPE == 5) ? 2u : k_taps * k_ch;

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

    sketch::multitap_spec<float, k_taps> spec(std::uint32_t less) {
        sketch::multitap_spec<float, k_taps> s{{}, k_longest, k_glide};
        for (std::size_t i = 0; i < k_taps; ++i) {
            s.taps[i] = {static_cast<std::uint32_t>(560u * (i + 1u)) - less, k_fraction};
        }
        return s;
    }

    using Design = sketch::multitap_design<float, k_taps, k_read>;

    Design design(std::uint32_t less) {
        return Design::make(spec(less)).value();
    }

} // namespace

#if TAPS_SHAPE == 6
using Line = delay_line<float, 1, k_read>;
CATENAE_CONSTINIT float s_backings[k_taps][k_longest + 3];
Line::state             s_states[k_taps];

static Line line_at(std::size_t t) {
    return Line(delay_line_design<float, k_read>::from_spec({spec(0).taps[t].frames, k_fraction, k_longest, 0}).value());
}
#elif TAPS_SHAPE != 7
using Stage = sketch::multitap<float, k_ch, k_taps, k_read, k_summed, k_frames, k_by_tap>;
CATENAE_CONSTINIT float s_backing[(k_longest + 3 + 63) * k_ch];
Stage::state            s_state;
#endif

int main() {
    std::uint64_t hash = k_fnv_basis;
#if TAPS_SHAPE == 7
    for (int call = 0; call < k_calls; ++call) {
        const auto asked = spec(static_cast<std::uint32_t>(call % 97));
        catenae_call_begin();
        const auto made = Design::make(asked);
        catenae_call_end();
        mix_in(hash, made.value().decay);
        mix_in(hash, made.value().pull);
        mix_in(hash, made.value().spec.taps[k_taps - 1u].fraction);
    }
#else
#if TAPS_SHAPE == 6
    static Line  s_lines[k_taps] = {line_at(0), line_at(1), line_at(2), line_at(3),
                                    line_at(4), line_at(5), line_at(6), line_at(7)};
    no_workspace ws{};
    for (std::size_t t = 0; t < k_taps; ++t) {
        s_lines[t].reset(s_states[t], span<float>(s_backings[t], s_lines[t].backing_size()));
    }
#else
    sketch::multitap_gains<float, k_taps> gains{};
    for (std::size_t t = 0; t < k_taps; ++t) {
        gains.gains[t] = {gain_of(t, 0), gain_of(t, 1)};
    }
    Stage stage(design(0), gains);
    stage.reset(s_state, span<float>(s_backing, stage.backing_size()));
#if TAPS_SHAPE == 3
    const Design there = design(97);
    const Design back  = design(0);
#endif
#if TAPS_SHAPE == 4
    mix_design<float, 8, 2> panned{};
    for (std::size_t o = 0; o < 2; ++o) {
        for (std::size_t t = 0; t < k_taps; ++t) {
            panned.matrix[(o * k_taps) + t] = gain_of(t, o);
        }
    }
    const mix<float, 8, 2>         mixer(panned);
    static mix<float, 8, 2>::state mixed{};
    no_workspace                   ws{};
    mixer.reset(mixed);
#endif
#endif
    for (int call = -k_fill; call < k_calls; ++call) {
        const bool counted = call >= 0;
        fill();
#if TAPS_SHAPE == 1
        if (call == 0) {
            stage.set_design(design(97));
        }
#elif TAPS_SHAPE == 2
        if (call == 0) {
            auto moved = spec(0);
            moved.taps[3].frames -= 97u;
            stage.set_design(Design::make(moved).value());
        }
#elif TAPS_SHAPE == 3
        if (counted) {
            stage.set_design(call % 2 == 0 ? there : back);
        }
#endif
        if (counted) {
            catenae_call_begin();
        }
#if TAPS_SHAPE == 6
        for (std::size_t t = 0; t < k_taps; ++t) {
            // Each line's output is a channel of its own: frame-major planes, hashed below.
            s_lines[t].run(s_states[t], ws, span<const float>(s_in), span<float>(s_out.data() + (t * k_frames), k_frames));
        }
#elif TAPS_SHAPE == 4
        stage.run(s_state, span<const float>(s_in), span<float>(s_taps));
        mixer.run(mixed, ws, span<const float>(s_taps), span<float>(s_out));
#else
        stage.run(s_state, span<const float>(s_in), span<float>(s_out));
#endif
        if (counted) {
            catenae_call_end();
            for (const float v : s_out) {
                mix_in(hash, v);
            }
        }
    }
#endif
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
