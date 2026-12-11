/// @file expander_main.cpp
/// The lead's workloads for the audit of 2026-12-11 (docs/audits/2026-12-11-key-design.md): each
/// keyed stage against its unkeyed self over the same signal, its key each frame's sample of the
/// larger magnitude, so that a pair's outputs are the same bits and its costs compare like for
/// like. 200 calls of 64 stereo frames in float, as key_main.cpp's are. AUDIT_KIND:
//
//    1  exp_lib        the library's expander<float, 2>
//    2  exp_key1       the sketch's expander<float, 2>, detect::key<1>
//    3  comp_lib       the library's compressor<float, 2>
//    4  comp_key1      the sketch's compressor<float, 2>, detect::key<1>
//
// Copyright 2026 Timothy Place

#include <array>
#include <cinttypes>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/compressor.h"
#include "catenae/expander.h"
#include "key_sketch.h"

namespace {

using namespace catenae;

constexpr std::size_t k_frames = 64;
constexpr int         k_calls  = 200;

#if AUDIT_KIND == 1
using Stage = catenae::expander<float, 2>;
#elif AUDIT_KIND == 2
using Stage = sketch::expander<float, 2, sketch::detect::key<1>>;
#elif AUDIT_KIND == 3
using Stage = catenae::compressor<float, 2>;
#else
using Stage = sketch::compressor<float, 2, sketch::detect::key<1>>;
#endif

CATENAE_CONSTINIT std::array<float, k_frames * 2> s_in{};
CATENAE_CONSTINIT std::array<float, k_frames * 2> s_out{};
CATENAE_CONSTINIT std::array<float, k_frames> s_key{};
std::uint32_t g_seed = 12345u;

double next(double level) {
    g_seed = g_seed * 1664525u + 1013904223u;
    return level * (static_cast<double>(g_seed >> 8) / 8388608.0 - 1.0);
}

void fill(int call) {
    const double level = (call / 20) % 2 == 0 ? 0.5 : 0.02;
    for (auto& v : s_in) {
        v = static_cast<float>(next(level));
    }
    for (std::size_t f = 0; f < k_frames; ++f) {
        const float a = s_in[2 * f];
        const float b = s_in[2 * f + 1];
        s_key[f]      = std::fabs(a) >= std::fabs(b) ? a : b;
    }
}

void mix_in(std::uint64_t& hash, float v) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof v);
    hash = (hash ^ bits) * 1099511628211ull;
}

Stage make_stage() {
#if AUDIT_KIND <= 2
    return Stage(expander_design<float>::make(expander_spec{-40.0, 3.0, 4.0, 40.0, 24.0, 480u, 2400.0}).value());
#else
    return Stage(compressor_design<float>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0}).value());
#endif
}

} // namespace

int main() {
    std::uint64_t hash  = 14695981039346656037ull;
    const Stage   stage = make_stage();
    static typename stage_traits<Stage>::state     st{};
    static typename stage_traits<Stage>::workspace ws{};
    stage_traits<Stage>::reset(stage, st);
    for (int call = 0; call < k_calls; ++call) {
        fill(call);
        catenae_call_begin();
#if AUDIT_KIND == 2 || AUDIT_KIND == 4
        stage.run(st, ws, span<const float>(s_in), span<float>(s_out), span<const float>(s_key));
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
