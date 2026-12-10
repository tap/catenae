/// @file control_main.cpp
/// The workloads docs/design/control.md counts (its section 7), one a binary, chosen at compile time
/// as the ratchet's are (bench/icount/svf_main.cpp): 200 calls of 64 frames, each call between
/// tools/probe/call_marker.h's markers, so the counting plugin's total over its calls is the
/// figure. Throwaway.
//
// Copyright 2026 Timothy Place
//
//   SK_KIND   what runs (below)        SK_T      float, catenae::q31 or catenae::q15
//   SK_CH     the audio's channels     SK_FIXED  1 where SK_T is a fixed-point format
//
//    1  svf_steady     the library's svf<S, Ch, 2>, a Butterworth low-pass at 0.1, never changing
//    2  svf_ramp       the same, a new design before each call over a ramp of 128, so every frame ramps
//    3  ctl_tan        the sketch's controlled filter, g by tan of the control, the control a slow sweep
//    4  ctl_fit        the same, g by the fit
//    5  ctl_fit_fast   the same, the control moving two octaves in four frames
//    6  ctl_g          the same, the control g itself
//    7  ctl_extra      the control as one more channel of the input: the host's interleave, then the filter
//   17  ctl_fit_ramp   kind 4 with k and the mixes ramping to a new design at the same time
//   18  svf_ramp_long  kind 2 like for like with a control: one ramp of 16,384 frames set before the first call,
//                      so every frame ramps and no call starts a ramp
//   19  svf_bare       kind 1 with the stage's own run() called, and no chain
//    8  chain3_whole   gain | svf | gain through the library's chain, 64 frames in one call
//    9  chain3_split   the same 64 frames in two calls, of 17 and 47
//   10  chain6_whole   gain | svf | gain | svf | gain | gain, one call
//   11  chain6_split   two calls
//   12  octaves_libm   64 values of octaves to a frequency by exp2 of the maths library, in float
//   13  octaves_fit    by the log domain's quotient, in float or in integers (Q7.24 to q31)
//   15  g_tan          64 values of a frequency to g by tan, in float
//   16  g_fit          by the fit, in float or in integers (q31 to Q5.26)

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/gain.h"
#include "catenae/svf.h"
#include "control_sketch.h"

#ifndef SK_KIND
#error "SK_KIND"
#endif
#ifndef SK_T
#define SK_T float
#endif
#ifndef SK_FIXED
#define SK_FIXED 0
#endif
#ifndef SK_CH
#define SK_CH 2
#endif

namespace {

constexpr int           k_calls     = 200;
constexpr std::size_t   k_frames    = 64;
constexpr std::size_t   k_ch        = SK_CH;
constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
constexpr std::uint32_t k_ramp      = 128;

using sample     = SK_T;
using value_type = catenae::storage_t<sample>;
using design     = catenae::svf_design<sample, 2>;
using filter     = sketch::controlled<sample, k_ch, 2>;
using control    = filter::control_type;

static_assert((SK_FIXED != 0) == catenae::format_traits<sample>::is_fixed_point, "SK_FIXED: 1 where SK_T is fixed-point");

// The Butterworth low-pass of two sections at 0.1 of the rate and at 0.05, make()'s rows
// (bench/icount/svf_main.cpp); and a second pair of k and mixes for a ramp beside a control.
#if !SK_FIXED
constexpr design::table_type k_rows_a = {
    {{0.324919701f, 1.84775901f, 0.0f, 0.0f, 1.0f}, {0.324919701f, 0.765366852f, 0.0f, 0.0f, 1.0f}}};
constexpr design::table_type k_rows_b = {
    {{0.324919701f, 1.2f, 1.0f, -1.2f, -1.0f}, {0.324919701f, 0.5f, 1.0f, -0.5f, -1.0f}}};
constexpr design k_at_0_1 = design::from_table(k_rows_a, {4.02118683f, 2.50654411f, 769, 79, 1.83516666e-35f}, k_ramp);
[[maybe_unused]] constexpr design k_at_0_05 = design::from_table(
    {{{0.158384442f, 1.84775901f, 0.0f, 0.0f, 1.0f}, {0.158384442f, 0.765366852f, 0.0f, 0.0f, 1.0f}}},
    {8.24931335f, 4.33067036f, 1474, 147, 2.50035942e-35f}, k_ramp);
constexpr control k_low  = 0.0002f;
constexpr control k_high = 0.98f;
#else
constexpr design::table_type k_rows_a = {{{21804992, 124001008, 0, 0, 67108864}, {21804992, 51362900, 0, 0, 67108864}}};
constexpr design::table_type k_rows_b = {
    {{21804992, 80530637, 67108864, -80530637, -67108864}, {21804992, 33554432, 67108864, -33554432, -67108864}}};
constexpr design k_at_0_1 = design::from_table(k_rows_a, {2.18f, 0.57f, 98, 37, 0.0f}, k_ramp);
[[maybe_unused]] constexpr design k_at_0_05 = design::from_table(
    {{{10629000, 124001008, 0, 0, 67108864}, {10629000, 51362900, 0, 0, 67108864}}}, {4.46f, 0.98f, 190, 70, 0.0f},
    k_ramp);
constexpr control k_low  = 429497;     // 0.0002 in q31
constexpr control k_high = 2104533975; // 0.98
#endif

/// A sample half its format's full scale at most, from the generator's word.
template <typename V>
V input_of(std::uint32_t seed) noexcept {
    if constexpr (std::is_same<V, float>::value) {
        return static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
    }
    else if constexpr (std::is_same<V, std::int16_t>::value) {
        return static_cast<std::int16_t>(static_cast<std::int32_t>(seed / 131072u) - 16384);
    }
    else {
        return static_cast<std::int32_t>(static_cast<std::int64_t>(seed / 2u) - 1073741824);
    }
}

/// Frame n's control in octaves, Q7.24. Slow: a triangle from 7 octaves below Nyquist to 2 and
/// back in 19,200 frames, 25 octaves a second at 48 kHz. Fast: a sine of eight frames, one octave
/// each side of 3 below.
constexpr std::int32_t octaves_at(std::uint32_t n, bool fast) noexcept {
    if (fast) {
        constexpr std::array<std::int32_t, 8> around = {0, 11863283, 16777216, 11863283, 0, -11863283, -16777216, -11863283};
        return -3 * 16777216 + around[n % 8u];
    }
    const std::uint32_t at   = n % 19200u;
    const std::uint32_t up   = at < 9600u ? at : 19200u - at;
    return -7 * 16777216 + static_cast<std::int32_t>(up * 8738u);
}

/// The control's value for those octaves, in the filter's control type.
control control_at(std::uint32_t n, bool fast) noexcept {
    const std::int32_t c = sketch::octaves_q31(octaves_at(n, fast));
#if SK_FIXED
    return c;
#else
    return static_cast<float>(c) / 2147483648.0f;
#endif
}

template <typename V>
void mix_in(std::uint64_t& hash, const V& v) noexcept {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &v, sizeof v);
    hash ^= bits;
    hash *= k_fnv_prime;
}

std::array<value_type, k_frames * k_ch> s_in{};
std::array<value_type, k_frames * k_ch> s_out{};
std::array<control, k_frames>           s_control{};
std::uint32_t                           s_seed = 1;

void fill_input() noexcept {
    for (value_type& v : s_in) {
        s_seed = s_seed * 1664525u + 1013904223u;
        v      = input_of<value_type>(s_seed);
    }
}

#if SK_KIND == 1 || SK_KIND == 2 || SK_KIND == 18
auto s_path  = catenae::chain(catenae::svf<sample, k_ch, 2>{k_at_0_1});
using path_t = decltype(s_path);
CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};
#elif SK_KIND == 19
using stage_t = catenae::svf<sample, k_ch, 2>;
constexpr stage_t                 k_stage{k_at_0_1};
CATENAE_CONSTINIT stage_t::state  s_stage_state{};
stage_t::workspace                s_workspace{};
#elif SK_KIND >= 8 && SK_KIND <= 11
#if SK_KIND <= 9
auto s_path = catenae::gain<float, 2>{0.5f, 0} | catenae::svf<float, 2, 2>{k_at_0_1} | catenae::gain<float, 2>{2.0f, 0};
#else
auto s_path = catenae::gain<float, 2>{0.5f, 0} | catenae::svf<float, 2, 2>{k_at_0_1} | catenae::gain<float, 2>{2.0f, 0}
              | catenae::svf<float, 2, 2>{k_at_0_05} | catenae::gain<float, 2>{0.5f, 0} | catenae::gain<float, 2>{2.0f, 0};
#endif
using path_t = decltype(s_path);
CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};
#else
constexpr filter k_filter{k_rows_a, k_low, k_high};
filter::state    s_state{};
#endif

#if SK_KIND == 15 || SK_KIND == 16
std::array<filter::word_type, k_frames> s_made{};
#endif

} // namespace


// Kinds 3, 4, 15 and 16 are the opening measurement of the design's step 3, which bench.yml counts
// on its six keys when asked (its input control_sketch): the step is a function of its own, so
// that callgrind counts it on the host inside catenae_host_counted() and QEMU between the markers
// it holds, one bracket a call.
#if SK_KIND == 3 || SK_KIND == 4 || SK_KIND == 15 || SK_KIND == 16
#define SK_BRACKETS 1
extern "C" CATENAE_PROBE_NOINLINE void catenae_host_counted() noexcept {
    catenae_call_begin();
#if SK_KIND == 3
    k_filter.run<sketch::how::tan>(s_state, s_in.data(), s_control.data(), s_out.data(), k_frames);
#elif SK_KIND == 4
    k_filter.run<sketch::how::fit>(s_state, s_in.data(), s_control.data(), s_out.data(), k_frames);
#else
    for (std::size_t f = 0; f < k_frames; ++f) {
#if SK_KIND == 15
        s_made[f] = k_filter.g_of<sketch::how::tan>(s_control[f]);
#else
        s_made[f] = k_filter.g_of<sketch::how::fit>(s_control[f]);
#endif
    }
#endif
    catenae_call_end();
}
#else
#define SK_BRACKETS 0
#endif


int main() {
    std::uint64_t hash = k_fnv_basis;
#if SK_KIND == 1 || SK_KIND == 2 || SK_KIND == 18 || (SK_KIND >= 8 && SK_KIND <= 11)
    s_path.reset(s_memory.state);
#if SK_KIND == 18
    catenae::apply_design<0>(s_path, k_at_0_05.with_ramp_frames(16384));
#endif
#elif SK_KIND == 19
    k_stage.reset(s_stage_state);
#else
    k_filter.reset(s_state);
#endif
    for (int call = 0; call < k_calls; ++call) {
        fill_input();
        const auto first = static_cast<std::uint32_t>(call) * static_cast<std::uint32_t>(k_frames);
#if SK_KIND == 1 || SK_KIND == 2 || SK_KIND == 18
#if SK_KIND == 2
        catenae::apply_design<0>(s_path, call % 2 == 0 ? k_at_0_05 : k_at_0_1);
#endif
        catenae_call_begin();
        s_path.process(s_memory, s_in, s_out);
        catenae_call_end();
#elif SK_KIND == 19
        catenae_call_begin();
        const std::size_t ran = k_stage.run(s_stage_state, s_workspace, s_in, s_out);
        catenae_call_end();
        if (ran != k_frames) {
            return 1;
        }
#elif SK_KIND == 8 || SK_KIND == 10
        catenae_call_begin();
        s_path.process(s_memory, s_in, s_out);
        catenae_call_end();
#elif SK_KIND == 9 || SK_KIND == 11
        catenae_call_begin();
        const catenae::span<const value_type> in(s_in);
        const catenae::span<value_type>       out(s_out);
        std::size_t made = s_path.process(s_memory, in.first(17 * k_ch), out.first(17 * k_ch));
        made += s_path.process(s_memory, in.subspan(17 * k_ch), out.subspan(17 * k_ch));
        catenae_call_end();
        if (made != k_frames) {
            return 1;
        }
#elif SK_KIND == 3 || SK_KIND == 4 || SK_KIND == 5 || SK_KIND == 6 || SK_KIND == 17
        for (std::size_t f = 0; f < k_frames; ++f) {
            const control c = control_at(first + static_cast<std::uint32_t>(f), SK_KIND == 5);
#if SK_KIND == 6
#if SK_FIXED
            s_control[f] = sketch::fit_g_q26(c);
#else
            s_control[f] = sketch::fit_g(c);
#endif
#else
            s_control[f] = c;
#endif
        }
#if SK_KIND == 17
        k_filter.ramp_to(s_state, call % 2 == 0 ? k_rows_b : k_rows_a, k_ramp);
#endif
#if SK_BRACKETS
        catenae_host_counted();
#else
        catenae_call_begin();
#if SK_KIND == 6
        k_filter.run<sketch::how::g_itself>(s_state, s_in.data(), s_control.data(), s_out.data(), k_frames);
#else
        k_filter.run<sketch::how::fit>(s_state, s_in.data(), s_control.data(), s_out.data(), k_frames);
#endif
        catenae_call_end();
#endif
#elif SK_KIND == 7
        static std::array<value_type, k_frames * (k_ch + 1)> joined{};
        for (std::size_t f = 0; f < k_frames; ++f) {
            s_control[f] = control_at(first + static_cast<std::uint32_t>(f), false);
        }
        catenae_call_begin();
        for (std::size_t f = 0; f < k_frames; ++f) {
            for (std::size_t c = 0; c < k_ch; ++c) {
                joined[f * (k_ch + 1) + c] = s_in[f * k_ch + c];
            }
            joined[f * (k_ch + 1) + k_ch] = s_control[f];
        }
        k_filter.run_extra_channel<sketch::how::fit>(s_state, joined.data(), s_out.data(), k_frames);
        catenae_call_end();
#elif SK_KIND == 12 || SK_KIND == 13
#if SK_FIXED
        static std::array<std::int32_t, k_frames> octaves{};
        static std::array<std::int32_t, k_frames> made{};
        for (std::size_t f = 0; f < k_frames; ++f) {
            octaves[f] = octaves_at(first + static_cast<std::uint32_t>(f), false);
        }
        catenae_call_begin();
        for (std::size_t f = 0; f < k_frames; ++f) {
            made[f] = sketch::octaves_q31(octaves[f]);
        }
        catenae_call_end();
#else
        static std::array<float, k_frames> octaves{};
        static std::array<float, k_frames> made{};
        for (std::size_t f = 0; f < k_frames; ++f) {
            octaves[f] = static_cast<float>(octaves_at(first + static_cast<std::uint32_t>(f), false)) / 16777216.0f;
        }
        catenae_call_begin();
        for (std::size_t f = 0; f < k_frames; ++f) {
#if SK_KIND == 12
            made[f] = sketch::octaves_libm(octaves[f]);
#else
            made[f] = sketch::octaves_fit(octaves[f]);
#endif
        }
        catenae_call_end();
#endif
        mix_in(hash, made[0]);
        mix_in(hash, made[k_frames - 1]);
#elif SK_KIND == 15 || SK_KIND == 16
        for (std::size_t f = 0; f < k_frames; ++f) {
            s_control[f] = control_at(first + static_cast<std::uint32_t>(f), false);
        }
        catenae_host_counted();
        mix_in(hash, s_made[0]);
        mix_in(hash, s_made[k_frames - 1]);
#else
#error "SK_KIND: see the list above"
#endif
        mix_in(hash, s_out[0]);
        mix_in(hash, s_out[s_out.size() - 1]);
    }
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
#if SK_BRACKETS
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 " brackets=%d\n", high, low, k_calls);
#else
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
#endif
    return 0;
}
