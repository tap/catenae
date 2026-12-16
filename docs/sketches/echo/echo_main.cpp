/// @file echo_main.cpp
/// The workloads docs/design/feedback_delay.md counts, one a binary, chosen at compile time as the
/// ratchet's are: 200 calls of 64 frames, each between tools/probe/call_marker.h's markers.
/// Throwaway. Every workload is stereo float unless it says mono, Hermite unless it says
/// otherwise, its loop the DC blocker and its chunk 32: time 4800.37 frames (4800 for a truncated
/// read), longest 9600, feedback 0.5, mix 0.5. A glide's or a ramp's workload sets its design
/// before the first call and lasts past the 12,800 frames counted. The checksum hashes every
/// sample written. ECHO_KIND:
//
//    1  echo_rest            at rest
//    2  echo_rest_linear     linear, at rest
//    3  echo_rest_trunc      truncated, at rest
//    4  echo_glide           a glide from 9000 to 1000 frames over 48000
//    5  echo_ramp            the feedback to 0.8 and the mix to 0.9 over 20000 frames
//    6  echo_control         the time a control, a triangle from 4700 to 4900 frames, its period 4000
//    7  echo_rest_mono       kind 1, one channel
//    8  echo_svf             kind 1 with catenae::svf<float, 2, 1>, a low-pass at 0.1, in the loop
//    9  trial_echo           the trial's delay_line<float, 2, 9600>: 100.0077 ms, fb 0.5, mix 50
//   10  echo_rest_chunk8     kind 1, chunk 8
//   11  echo_rest_chunk64    kind 1, chunk 64 (a call is one chunk)
//   12  echo_no_loop         kind 1 with no loop stage
//   13  echo_control_trunc   kind 6, truncated
//   14  echo_glide_mono      kind 4, one channel
//
// Copyright 2026 Timothy Place

#include <array>
#include <cinttypes>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "echo_sketch.h"
#if ECHO_KIND == 8
#include "catenae/svf.h"
#endif
#if ECHO_KIND == 9
#include "trial/taptools/delay_line.h"
#endif

namespace {

    using namespace catenae;
    using sketch::delay_read;

    constexpr std::size_t k_frames = 64;
    constexpr int         k_calls  = 200;

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;

#if ECHO_KIND == 7 || ECHO_KIND == 14
    constexpr std::size_t k_ch = 1;
#else
    constexpr std::size_t k_ch = 2;
#endif

#if ECHO_KIND == 2
    constexpr delay_read k_read = delay_read::linear;
#elif ECHO_KIND == 3 || ECHO_KIND == 13
    constexpr delay_read k_read = delay_read::truncated;
#else
    constexpr delay_read k_read = delay_read::hermite;
#endif

#if ECHO_KIND == 10
    constexpr std::size_t k_chunk = 8;
#elif ECHO_KIND == 11
    constexpr std::size_t k_chunk = 64;
#else
    constexpr std::size_t k_chunk = 32;
#endif

#if ECHO_KIND == 6 || ECHO_KIND == 13
    constexpr bool k_controlled = true;
#else
    constexpr bool k_controlled = false;
#endif

#if ECHO_KIND == 8
    using loop_type = catenae::svf<float, k_ch, 1>;
#elif ECHO_KIND == 12
    using loop_type = sketch::no_loop<float, k_ch>;
#else
    using loop_type = sketch::dc_blocker<float, k_ch>;
#endif

    CATENAE_CONSTINIT std::array<float, k_frames * k_ch> s_in{};
    CATENAE_CONSTINIT std::array<float, k_frames * k_ch> s_out{};
    CATENAE_CONSTINIT std::array<float, k_frames>        s_time{};

    std::uint32_t g_seed = 12345u;
    std::uint32_t g_frame = 0u;

    void fill() {
        for (auto& v : s_in) {
            g_seed = g_seed * 1664525u + 1013904223u;
            v      = (static_cast<float>(g_seed >> 8) * (1.0f / 8388608.0f) - 1.0f) * 0.5f;
        }
        // A triangle in integers, filled in every image alike: no maths library in any driver
        // (the audit's finding 31).
        for (auto& t : s_time) {
            const std::uint32_t phase = g_frame % 4000u;
            t = 4700.0f + static_cast<float>(phase < 2000u ? phase : 4000u - phase) * 0.1f;
            ++g_frame;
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

} // namespace

#if ECHO_KIND != 9
using Stage = sketch::echo<float, k_ch, k_read, loop_type, k_chunk, k_controlled>;
CATENAE_CONSTINIT float s_backing[(9600 + sketch::line_reach<k_read>) * k_ch];
Stage::workspace        s_ws;
#endif

int main() {
    std::uint64_t hash = k_fnv_basis;
#if ECHO_KIND == 9
    using Stage = catenae_trial::delay_line<float, 2, 9600>;
    const Stage stage(catenae_trial::delay_design<float>::from_spec({100.0077083, 0.5, 50.0, catenae_trial::delay_interp::hermite, 20.0},
                                                                    48000.0)
                          .value());
    static Stage::state st{};
    no_workspace        ws{};
    stage.reset(st);
#else
    using Design = Stage::design_type;
    const float f = k_read == delay_read::truncated ? 0.0f : 0.37f;
#if ECHO_KIND == 4 || ECHO_KIND == 14
    Stage stage(Design::from_spec({9000, f, 9600, 48000, 0.5f, 0.5f, 960}).value());
#elif ECHO_KIND == 8
    Stage stage(Design::from_spec({4800, f, 9600, 4800, 0.5f, 0.5f, 960}).value(),
                loop_type(svf_design<float, 1>::from_spec({svf_response::lowpass, 0.1f, 0.7071f, 0.0f, 0.0f, 0.0f, 0})
                              .value()));
#else
    Stage stage(Design::from_spec({4800, f, 9600, 4800, 0.5f, 0.5f, 960}).value());
#endif
    static Stage::state st{};
    Stage::workspace&   ws = s_ws;
    stage.reset(st, span<float>(s_backing, sizeof s_backing / sizeof s_backing[0]));
#if ECHO_KIND == 4 || ECHO_KIND == 14
    stage.set_design(Design::from_spec({1000, f, 9600, 48000, 0.5f, 0.5f, 960}).value());
#elif ECHO_KIND == 5
    stage.set_design(Design::from_spec({4800, f, 9600, 4800, 0.8f, 0.9f, 20000}).value());
#endif
#endif
    for (int call = 0; call < k_calls; ++call) {
        fill();
        catenae_call_begin();
#if ECHO_KIND == 6 || ECHO_KIND == 13
        stage.run(st, ws, span<const float>(s_in), span<float>(s_out), span<const float>(s_time));
#else
        stage.run(st, ws, span<const float>(s_in), span<float>(s_out));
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
