/// @file delay_main.cpp
/// The workloads docs/design/caller_storage.md counts, one a binary, chosen at compile time as
/// the ratchet's are: 200 calls of 64 frames, each between tools/probe/call_marker.h's markers.
/// Throwaway. Every workload is stereo float unless it says mono; its delay is 4800 frames and
/// 0.37 (0 for a truncated read), its longest 9600. A fade's workload sets its designs before
/// the first call and its fades last longer than the 12,800 frames counted, so every counted
/// frame is in that phase. The checksum hashes every sample written. CS_KIND:
//
//    1  delay_fixed          the library's delay<float, 2, 4800>, a copy
//    2  trunc_rest           the sketch's truncated read, at rest
//    3  linear_rest          linear, at rest
//    4  hermite_rest         Hermite, at rest
//    5  hermite_fade2        Hermite, two reads crossfading
//    6  hermite_fade3        Hermite, three reads (a design set mid-fade)
//    7  linear_fade2         linear, two reads
//    8  trunc_fade2          truncated, two reads
//    9  hermite_rest_mono    kind 4, one channel
//   10  hermite_fade3_mono   kind 6, one channel
//   11  trial_delay          the trial's delay_line<float, 2, 9600>, Hermite, no feedback, all wet
//   12  hermite_horner_rest  kind 4 with each frame's read in the Horner form, TapTools'
//   13  reset_2s             one call: the reset of a stereo backing of 2 s at 48 kHz, Hermite's
//   14  linear_fade3         linear, three reads
//   15  trunc_fade3          truncated, three reads
//
// Copyright 2026 Timothy Place

#include <array>
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/delay.h"
#include "delay_line_sketch.h"
#if CS_KIND == 11
#include "trial/taptools/delay_line.h"
#endif

namespace {

    using namespace catenae;
    using sketch::delay_read;

    constexpr std::size_t k_frames = 64;
    constexpr int         k_calls  = 200;

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;

#if CS_KIND == 9 || CS_KIND == 10
    constexpr std::size_t k_ch = 1;
#else
    constexpr std::size_t k_ch = 2;
#endif

#if CS_KIND == 2 || CS_KIND == 8 || CS_KIND == 15
    constexpr delay_read k_read = delay_read::truncated;
#elif CS_KIND == 3 || CS_KIND == 7 || CS_KIND == 14
    constexpr delay_read k_read = delay_read::linear;
#else
    constexpr delay_read k_read = delay_read::hermite;
#endif

    CATENAE_CONSTINIT std::array<float, k_frames * k_ch> s_in{};
    CATENAE_CONSTINIT std::array<float, k_frames * k_ch> s_out{};

    std::uint32_t g_seed = 12345u;

    void fill() {
        for (auto& v : s_in) {
            g_seed = g_seed * 1664525u + 1013904223u;
            v      = static_cast<float>(static_cast<double>(g_seed >> 8) / 8388608.0 - 1.0) * 0.5f;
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

#if CS_KIND == 12
    /// Kind 4's stage with each read evaluated in the Horner form, every frame, from its fraction.
    struct horner {
        std::array<float, (9600 + 3) * 2> line{};
        std::uint32_t                     write = 0;
        static constexpr std::uint32_t    L     = 9603;

        void run(const float* in, float* out, std::size_t n, std::uint32_t d, float f) {
            for (std::size_t i = 0; i < n; ++i) {
                const std::uint32_t w = write;
                line[w * 2]     = in[i * 2];
                line[w * 2 + 1] = in[i * 2 + 1];
                write           = w + 1 == L ? 0 : w + 1;
                std::uint32_t b = w >= d + 2 ? w - (d + 2) : w + L - (d + 2);
                for (std::size_t c = 0; c < 2; ++c) {
                    float p[4];
                    std::uint32_t j = b;
                    for (float& v : p) {
                        v = line[j * 2 + c];
                        j = j + 1 == L ? 0 : j + 1;
                    }
                    const float p2 = p[0], p1 = p[1], p0 = p[2], pm1 = p[3];
                    const float c1 = 0.5f * (p1 - pm1);
                    const float c2 = pm1 - 2.5f * p0 + 2.0f * p1 - 0.5f * p2;
                    const float c3 = 0.5f * (p2 - pm1) + 1.5f * (p0 - p1);
                    out[i * 2 + c] = ((c3 * f + c2) * f + c1) * f + p0;
                }
            }
        }
    };
    CATENAE_CONSTINIT horner s_horner{};
#endif

} // namespace

#if CS_KIND == 13
CATENAE_CONSTINIT float s_backing[(96000 + 3) * 2];
#elif CS_KIND != 1 && CS_KIND != 11 && CS_KIND != 12
CATENAE_CONSTINIT float s_backing[(9600 + 3) * k_ch];
#endif

int main() {
    std::uint64_t hash = k_fnv_basis;
#if CS_KIND == 1
    using Stage = catenae::delay<float, 2, 4800>;
    const Stage stage;
    static stage_traits<Stage>::state st{};
    no_workspace ws{};
    stage_traits<Stage>::reset(stage, st);
#elif CS_KIND == 11
    using Stage = catenae_trial::delay_line<float, 2, 9600>;
    // 4800.37 frames at 48 kHz, no feedback, all wet, Hermite, ramps of 20 ms.
    const Stage stage(catenae_trial::delay_design<float>::from_spec({100.0077083, 0.0, 100.0, catenae_trial::delay_interp::hermite, 20.0},
                                                                    48000.0)
                          .value());
    static Stage::state st{};
    no_workspace ws{};
    stage.reset(st);
#elif CS_KIND == 12
#else
    using Stage  = sketch::delay_line<float, k_ch, k_read>;
    using Design = Stage::design_type;
    const float f = k_read == delay_read::truncated ? 0.0f : 0.37f;
#if CS_KIND == 13
    Stage stage(Design::from_spec({4800, f, 96000, 0}).value());
#else
    Stage stage(Design::from_spec({4800, f, 9600, 20000}).value());
#endif
    static Stage::state st{};
    no_workspace ws{};
#if CS_KIND == 13
    catenae_call_begin();
    stage.reset(st, span<float>(s_backing, sizeof s_backing / sizeof s_backing[0]));
    catenae_call_end();
#else
    stage.reset(st, span<float>(s_backing, sizeof s_backing / sizeof s_backing[0]));
#endif
#if CS_KIND == 5 || CS_KIND == 7 || CS_KIND == 8 || CS_KIND == 6 || CS_KIND == 10 || CS_KIND == 14 || CS_KIND == 15
    // A fade to 3000 frames; the first call takes it up.
    stage.set_design(Design::from_spec({3000, f, 9600, 20000}).value());
#endif
#if CS_KIND == 6 || CS_KIND == 10 || CS_KIND == 14 || CS_KIND == 15
    // One frame into it, a third read: the counted calls run three reads.
    {
        std::array<float, k_ch> one{};
        stage.run(st, ws, span<const float>(one.data(), k_ch), span<float>(one.data(), k_ch));
        stage.set_design(Design::from_spec({7000, f, 9600, 20000}).value());
    }
#endif
#endif
#if CS_KIND != 13
    for (int call = 0; call < k_calls; ++call) {
        fill();
        catenae_call_begin();
#if CS_KIND == 12
        s_horner.run(s_in.data(), s_out.data(), k_frames, 4800, 0.37f);
#else
        stage.run(st, ws, span<const float>(s_in), span<float>(s_out));
#endif
        catenae_call_end();
        for (const float v : s_out) {
            mix_in(hash, v);
        }
    }
#endif
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
