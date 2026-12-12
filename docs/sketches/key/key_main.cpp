/// @file key_main.cpp
/// The workloads docs/design/key.md counts, one a binary, chosen at compile time as the
/// ratchet's are: 200 calls of 64 frames, each between tools/probe/call_marker.h's markers.
/// Throwaway. Every workload is stereo, its stage run bare unless it says chain; a key is mono
/// unless it says otherwise; designs are made by make() before the count. Every workload reads
/// one input, and a key is drawn from it outside the count: a mono key is each frame's sample of
/// larger magnitude, its sign kept, and a stereo key the input itself, so that a keyed compressor
/// or expander writes its unkeyed self's bits and the two compare like for like. The checksum
/// hashes every sample written. KEY_KIND:
//
//    1  comp            the library's compressor<float, 2>
//    2  comp_sketch     the sketch's compressor<float, 2>, detect::input<>: kind 1's code
//    3  comp_key1       detect::key<1>
//    4  comp_key2       detect::key<2>
//    5  comp_deess      detect::input<biquad<float, 2>>, a high-pass at 5 kHz over the copy
//    6  comp_key1_hp    detect::key<1, biquad<float, 1>>, the same over a mono key's copy
//    7  exp_key1        the expander, detect::key<1>
//    8  agc             the library's agc<float, 2>
//    9  agc_key1        the sketch's agc keyed by a mono key, agc_design<float, 1>
//   10  comp_q31        the library's compressor<q31, 2>
//   11  comp_q31_key1   detect::key<1> in q31
//   12  comp_q31_deess  detect::input<biquad<q4_27, 2>> in q31
//   13  agc_q31         the library's agc<q31, 2>
//   14  agc_q31_key1    the sketch's agc<q31, 2> keyed by a mono key
//   15  comp_chain      kind 1 in a chain, process()
//   16  comp_key1_chain kind 3 in a chain, process() with key<K>(...)
//   17  comp_key1_held  kind 3's run_held: a flush's silent key
//   18  comp_q15        the library's compressor<q15, 2>
//   19  comp_q15_key1   detect::key<1> in q15
//   20  comp_key1_hp_held kind 6's run_held
//   21  exp             the library's expander<float, 2>
//   22  exp_sketch      the sketch's expander<float, 2>, detect::input<>
//   23  agc_key2        the sketch's agc keyed by a stereo key, agc_design<float, 2>
//   24  agc_q31_key2    the same in q31
//   25  exp_q31         the library's expander<q31, 2>
//   26  exp_q31_key1    the sketch's expander<q31, 2>, detect::key<1>
//   27  agc_q15         the library's agc<q15, 2>
//   28  agc_q15_key1    the sketch's agc<q15, 2> keyed by a mono key
//
// Copyright 2026 Timothy Place

#include <array>
#include <cinttypes>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/agc.h"
#include "catenae/biquad.h"
#include "catenae/compressor.h"
#include "catenae/expander.h"
#include "key_sketch.h"

namespace {

using namespace catenae;
namespace d = sketch::detect;

constexpr std::size_t k_frames = 64;
constexpr int         k_calls  = 200;
constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;

#if (KEY_KIND >= 10 && KEY_KIND <= 14) || KEY_KIND == 24 || KEY_KIND == 25 || KEY_KIND == 26
using S = q31;
#elif KEY_KIND == 18 || KEY_KIND == 19 || KEY_KIND == 27 || KEY_KIND == 28
using S = q15;
#else
using S = float;
#endif
using T = storage_t<S>;

#if KEY_KIND == 1 || KEY_KIND == 15
using Stage = catenae::compressor<S, 2>;
#elif KEY_KIND == 2
using Stage = sketch::compressor<S, 2>;
#elif KEY_KIND == 3 || KEY_KIND == 16 || KEY_KIND == 17 || KEY_KIND == 11 || KEY_KIND == 19
using Stage = sketch::compressor<S, 2, d::key<1>>;
#elif KEY_KIND == 4
using Stage = sketch::compressor<S, 2, d::key<2>>;
#elif KEY_KIND == 5
using Stage = sketch::compressor<S, 2, d::input<biquad<float, 2>>>;
#elif KEY_KIND == 6 || KEY_KIND == 20
using Stage = sketch::compressor<S, 2, d::key<1, biquad<float, 1>>>;
#elif KEY_KIND == 7 || KEY_KIND == 26
using Stage = sketch::expander<S, 2, d::key<1>>;
#elif KEY_KIND == 8 || KEY_KIND == 13 || KEY_KIND == 27
using Stage = catenae::agc<S, 2>;
#elif KEY_KIND == 9 || KEY_KIND == 14 || KEY_KIND == 28
using Stage = sketch::agc<S, 2, d::key<1>>;
#elif KEY_KIND == 21 || KEY_KIND == 25
using Stage = catenae::expander<S, 2>;
#elif KEY_KIND == 22
using Stage = sketch::expander<S, 2>;
#elif KEY_KIND == 23 || KEY_KIND == 24
using Stage = sketch::agc<S, 2, d::key<2>>;
#elif KEY_KIND == 10 || KEY_KIND == 18
using Stage = catenae::compressor<S, 2>;
#elif KEY_KIND == 12
using Stage = sketch::compressor<S, 2, d::input<biquad<q4_27, 2>>>;
#endif

constexpr std::size_t k_key_channels = KEY_KIND == 4 || KEY_KIND == 23 || KEY_KIND == 24 ? 2 : 1;

CATENAE_CONSTINIT std::array<T, k_frames * 2> s_in{};
CATENAE_CONSTINIT std::array<T, k_frames * 2> s_out{};
CATENAE_CONSTINIT std::array<T, k_frames * k_key_channels> s_key{};
std::uint32_t g_seed = 12345u;

/// A value in [-1, 1) scaled by `level`, from a linear congruential generator.
double next(double level) {
    g_seed = g_seed * 1664525u + 1013904223u;
    return level * (static_cast<double>(g_seed >> 8) / 8388608.0 - 1.0);
}

T sample(double x) {
    if constexpr (format_traits<S>::is_fixed_point) {
        return static_cast<T>(x * std::ldexp(1.0, format_traits<S>::fraction_bits));
    }
    else {
        return static_cast<T>(x);
    }
}

void fill(int call) {
    const double level = (call / 20) % 2 == 0 ? 0.5 : 0.02;
    for (auto& v : s_in) {
        v = sample(next(level));
    }
    for (std::size_t f = 0; f < k_frames; ++f) {
        const T a = s_in[2 * f];
        const T b = s_in[2 * f + 1];
        if constexpr (k_key_channels == 2) {
            s_key[2 * f]     = a;
            s_key[2 * f + 1] = b;
        }
        else {
            const double ma = a < T{0} ? -static_cast<double>(a) : static_cast<double>(a);
            const double mb = b < T{0} ? -static_cast<double>(b) : static_cast<double>(b);
            s_key[f]        = ma >= mb ? a : b;
        }
    }
}

void mix_in(std::uint64_t& hash, T v) {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &v, sizeof v);
    hash = (hash ^ bits) * 1099511628211ull;
}

Stage make_stage() {
    const compressor_spec cs{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0};
#if KEY_KIND == 5
    return Stage(compressor_design<S>::make(cs).value(),
                 biquad<float, 2>(biquad_design<float>::make(biquad_spec{biquad_response::highpass, 5000.0 / 48000.0, 0.7071, 0.0}).value()));
#elif KEY_KIND == 6 || KEY_KIND == 20
    return Stage(compressor_design<S>::make(cs).value(),
                 biquad<float, 1>(biquad_design<float>::make(biquad_spec{biquad_response::highpass, 5000.0 / 48000.0, 0.7071, 0.0}).value()));
#elif KEY_KIND == 12
    return Stage(compressor_design<S>::make(cs).value(),
                 biquad<q4_27, 2>(biquad_design<q4_27>::make(biquad_spec{biquad_response::highpass, 5000.0 / 48000.0, 0.7071, 0.0}).value()));
#elif KEY_KIND == 7 || KEY_KIND == 21 || KEY_KIND == 22 || KEY_KIND == 25 || KEY_KIND == 26
    return Stage(expander_design<S>::make(expander_spec{-40.0, 3.0, 4.0, 40.0, 24.0, 480u, 2400.0}).value());
#elif KEY_KIND == 8 || KEY_KIND == 13 || KEY_KIND == 23 || KEY_KIND == 24 || KEY_KIND == 27
    return Stage(agc_design<S, 2>::make(agc_spec{-20.0, 12.0, -12.0, -50.0, 9600.0, 480.0, 4800.0, 24000.0, 0.0}).value());
#elif KEY_KIND == 9 || KEY_KIND == 14 || KEY_KIND == 28
    return Stage(agc_design<S, 1>::make(agc_spec{-20.0, 12.0, -12.0, -50.0, 9600.0, 480.0, 4800.0, 24000.0, 0.0}).value());
#else
    return Stage(compressor_design<S>::make(cs).value());
#endif
}

} // namespace

int main() {
    std::uint64_t hash  = k_fnv_basis;
    const Stage   stage = make_stage();
    static typename stage_traits<Stage>::state     st{};
    static typename stage_traits<Stage>::workspace ws{};
    stage_traits<Stage>::reset(stage, st);
#if KEY_KIND == 15 || KEY_KIND == 16
    const auto path = chain(stage);
    static memory_of<decltype(path)> m{};
    path.reset(m.state);
#endif
    for (int call = 0; call < k_calls; ++call) {
        fill(call);
        catenae_call_begin();
#if KEY_KIND == 15
        static_cast<void>(path.process(m, s_in, s_out));
#elif KEY_KIND == 16
        static_cast<void>(path.process(m, s_in, s_out, key<Stage>(s_key)));
#elif KEY_KIND == 17 || KEY_KIND == 20
        stage.run_held(st, ws, span<const T>(s_in), span<T>(s_out));
#elif KEY_KIND == 3 || KEY_KIND == 4 || KEY_KIND == 6 || KEY_KIND == 7 || KEY_KIND == 9 || KEY_KIND == 11 \
    || KEY_KIND == 14 || KEY_KIND == 19 || KEY_KIND == 23 || KEY_KIND == 24 || KEY_KIND == 26 || KEY_KIND == 28
        stage.run(st, ws, span<const T>(s_in), span<T>(s_out), span<const T>(s_key));
#else
        stage.run(st, ws, span<const T>(s_in), span<T>(s_out));
#endif
        catenae_call_end();
        for (const T v : s_out) {
            mix_in(hash, v);
        }
    }
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
