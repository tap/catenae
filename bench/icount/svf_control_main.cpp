/// @file svf_control_main.cpp
/// @brief The state-variable filter whose corner is a control, in the ratchet: a slow control, a
/// fast one and one at rest at 1, 2 and 8 channels in float, q31 and q15, beside one long ramp of
/// the designed filter in float and q31.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_svf_ctl_slow_<T>_<C>   CATENAE_SVF_CONTROL_KIND=0: a triangle from 7 octaves
//                                         below Nyquist to 2 and back in 19,200 frames
//   catenae_icount_svf_ctl_fast_<T>_<C>   1: a sine of eight frames, an octave each way about 3
//                                         below Nyquist
//   catenae_icount_svf_ctl_rest_<T>_<C>   2: the control at the design's rest corner, 4 octaves
//                                         below Nyquist, every frame
//   catenae_icount_svf_long_ramp_<T>_<C>  3: the designed filter, svf<S, C, 2>, set once to a
//                                         design whose ramp is 16,384 frames, so every frame
//                                         counted ramps and none starts a ramp
//
// <T> is f32, q31 or q15 (CATENAE_SVF_CONTROL_T and CATENAE_SVF_CONTROL_FIXED) and <C> the
// channel count, 1, 2 or 8 (CATENAE_SVF_CONTROL_CH). The filter is a Butterworth low-pass of two
// sections from its table, over a range from 8 octaves below half the rate to 3, so from 2^-7 of
// Nyquist to 2^-2; it rests at 2^-4. Each scenario runs 200 calls of 64 frames through a chain of
// one, the control given by its stage and unit, the audio half its format's full scale from a
// linear congruential sequence and every frame's control a constant, so that under QEMU, where a
// count is the whole run's, nothing but the stage is counted. Each prints a checksum of the first
// and last value written each call.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"

#ifndef CATENAE_SVF_CONTROL_KIND
#define CATENAE_SVF_CONTROL_KIND 0
#endif
#ifndef CATENAE_SVF_CONTROL_T
#define CATENAE_SVF_CONTROL_T float
#endif
#ifndef CATENAE_SVF_CONTROL_FIXED
#define CATENAE_SVF_CONTROL_FIXED 0 // 1 where CATENAE_SVF_CONTROL_T names a fixed-point format
#endif
#ifndef CATENAE_SVF_CONTROL_CH
#define CATENAE_SVF_CONTROL_CH 2
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_calls     = 200;
    constexpr std::size_t   k_frames    = 64;
    constexpr std::size_t   k_ch        = CATENAE_SVF_CONTROL_CH;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    using sample     = CATENAE_SVF_CONTROL_T;
    using value_type = catenae::storage_t<sample>;
    using spec       = catenae::svf_spec<sample>;
    using real       = typename spec::real;

    static_assert((CATENAE_SVF_CONTROL_FIXED != 0) == catenae::format_traits<sample>::is_fixed_point,
                  "CATENAE_SVF_CONTROL_FIXED: 1 where CATENAE_SVF_CONTROL_T is a fixed-point format");

    using design = catenae::svf_design<sample, 2>;

    // The designs, as from_spec() gave them on the hosted Linux leg (a Butterworth low-pass of two
    // sections at 2^-5 and 2^-3 cycles per sample, Q 0.7071 asked), from their tables: under QEMU
    // a count is the whole run's, and a designer at start-up would be counted. In fixed point the
    // rows are q31's words, which are any fixed format's; the numbers are each format's own.
#if CATENAE_SVF_CONTROL_FIXED == 0
    [[maybe_unused]] constexpr design::table_type k_rest_rows = {
        {{0x1.936bbap-4f, 0x1.d906bcp+0f, 0x0p+0f, 0x0p+0f, 0x1p+0f},
         {0x1.936bbap-4f, 0x1.87de2ap-1f, 0x0p+0f, 0x0p+0f, 0x1p+0f}}};
    [[maybe_unused]] constexpr design::table_type k_goal_rows = {
        {{0x1.a8279ap-2f, 0x1.d906bcp+0f, 0x0p+0f, 0x0p+0f, 0x1p+0f},
         {0x1.a8279ap-2f, 0x1.87de2ap-1f, 0x0p+0f, 0x0p+0f, 0x1p+0f}}};
    [[maybe_unused]] constexpr catenae::svf_numbers k_rest_numbers  = {0x1.a88114p+3f, 0x1.adbe58p+2f, 2332, 231,
                                                                       0x1.6ba6e8p-115f};
    [[maybe_unused]] constexpr catenae::svf_numbers k_goal_numbers  = {0x1.93c0d4p+1f, 0x1.1ce1f4p+1f, 636, 66,
                                                                       0x1.71c918p-116f};
    [[maybe_unused]] constexpr catenae::svf_numbers k_range_numbers = {0x1.a88114p+3f, 0x1.23d604p+7f, 18327, 1806,
                                                                       0x1.1df3d4p-112f};
#else
    [[maybe_unused]] constexpr design::table_type k_rest_rows = {
        {{6609646, 124001008, 0, 0, 67108864}, {6609646, 51362900, 0, 0, 67108864}}};
    [[maybe_unused]] constexpr design::table_type k_goal_rows = {
        {{27797402, 124001008, 0, 0, 67108864}, {27797402, 51362900, 0, 0, 67108864}}};
    constexpr bool                                  k_q15           = std::is_same<sample, catenae::q15>::value;
    [[maybe_unused]] constexpr catenae::svf_numbers k_rest_numbers  = {0x1.a88116p+3f, 0x1.adbe7cp+2f,
                                                                      k_q15 ? 329u : 496u, 231, 0.0f};
    [[maybe_unused]] constexpr catenae::svf_numbers k_goal_numbers  = {0x1.93c0d4p+1f, 0x1.1ce1f4p+1f, 137, 66, 0.0f};
    [[maybe_unused]] constexpr catenae::svf_numbers k_range_numbers = {0x1.a88116p+3f, 0x1.23d5d4p+7f,
                                                                       k_q15 ? 2586u : 3916u, 1806, 0.0f};
#endif

#if CATENAE_SVF_CONTROL_KIND == 3
    using stage = catenae::svf<sample, k_ch, 2>;

    /// The designed filter at the rest corner, which a design of 16,384 frames' ramp replaces.
    constexpr stage made() noexcept {
        return stage{design::from_table(k_rest_rows, k_rest_numbers, 0)};
    }

    /// What the long ramp goes to: the low-pass at 2^-3 of the rate.
    constexpr design goal() noexcept {
        return design::from_table(k_goal_rows, k_goal_numbers, 16384);
    }
#else
    using stage        = catenae::svf<sample, k_ch, 2, catenae::svf_control::frequency>;
    using controlled   = catenae::svf_controlled_design<sample, 2>;
    using control_type = controlled::control_type;

    /// A fraction of Nyquist as the control's value, in a constant expression: itself, or its q31
    /// word rounded to the nearest (every value here is positive). A template, so that the branch
    /// a format does not take is not compiled for it.
    template <typename T>
    constexpr T control_as(double fraction) noexcept {
        if constexpr (std::is_same<T, float>::value) {
            return static_cast<T>(fraction);
        }
        else {
            return static_cast<T>(static_cast<long long>(fraction * 2147483648.0 + 0.5));
        }
    }

    /// A factor of 1, a low-pass's: in fixed point a Q2.30 word.
    constexpr controlled::factor_type k_unit_factor =
        controlled::factor_type{CATENAE_SVF_CONTROL_FIXED ? 1073741824 : 1};

    /// The controlled low-pass over 2^-8 to 2^-3 of the rate, resting at 2^-5, made the same way.
    constexpr stage made() noexcept {
        return stage{controlled::from_table(design::from_table(k_rest_rows, k_rest_numbers, 0),
                                            control_as<control_type>(0x1p-7), control_as<control_type>(0x1p-2),
                                            control_as<control_type>(0x1p-4), k_unit_factor, k_range_numbers)};
    }

    /// 2^x in a constant expression, for -8 < x <= 0: a series for its fraction, then halvings.
    [[maybe_unused]] constexpr double exp2_of(double x) noexcept {
        int whole = 0;
        while (x < 0.0) {
            x += 1.0;
            --whole;
        }
        const double y    = x * 0.69314718055994531;
        double       term = 1.0;
        double       sum  = 1.0;
        for (int i = 1; i < 20; ++i) {
            term = term * y / static_cast<double>(i);
            sum += term;
        }
        for (; whole < 0; ++whole) {
            sum *= 0.5;
        }
        return sum;
    }

    /// Every frame's control, a constant: so that nothing but the stage is counted.
    constexpr std::array<control_type, k_frames * k_calls> controls() noexcept {
        std::array<control_type, k_frames * k_calls> c{};
#if CATENAE_SVF_CONTROL_KIND == 0
        // The triangle steps by a ratio: 5 octaves in 9,600 frames, up and then down.
        const double step  = exp2_of(-5.0 / 9600.0);
        double       value = 0x1p-7;
        for (std::size_t n = 0; n < c.size(); ++n) {
            c[n]  = control_as<control_type>(value);
            value = (n % 19200u) < 9600u ? value / step : value * step;
        }
#elif CATENAE_SVF_CONTROL_KIND == 1
        // sin(pi n / 4) takes eight values, so the control does.
        constexpr double s       = 0.70710678118654752;
        const double     sine[8] = {0.0, s, 1.0, s, 0.0, -s, -1.0, -s};
        control_type     eight[8]{};
        for (std::size_t i = 0; i < 8u; ++i) {
            eight[i] = control_as<control_type>(exp2_of(-3.0 + sine[i]));
        }
        for (std::size_t n = 0; n < c.size(); ++n) {
            c[n] = eight[n % 8u];
        }
#else
        for (control_type& v : c) {
            v = control_as<control_type>(0x1p-4);
        }
#endif
        return c;
    }

    constexpr std::array<control_type, k_frames * k_calls> s_control = controls();
#endif

    auto s_path  = catenae::chain(made());
    using path_t = decltype(s_path);

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};

    /// A sample half its format's full scale at most, from the generator's word: a template, so
    /// that only its own format's branch is compiled.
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

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<value_type, k_frames * k_ch> in{};
    std::array<value_type, k_frames * k_ch> out{};
    std::uint64_t                           hash = k_fnv_basis;
    std::uint32_t                           seed = 1;
    for (int call = 0; call < k_calls; ++call) {
        for (value_type& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = input_of<value_type>(seed);
        }
#if CATENAE_SVF_CONTROL_KIND == 3
        s_path.process(s_memory, in, out);
#else
        const catenae::span<const control_type> c(s_control.data() + static_cast<std::size_t>(call) * k_frames,
                                                  k_frames);
        s_path.process(s_memory, in, out, catenae::control<stage, catenae::unit::frequency>(c));
#endif
        for (const std::size_t at : {std::size_t{0}, out.size() - 1}) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &out[at], sizeof(value_type));
            hash ^= bits;
            hash *= k_fnv_prime;
        }
    }
    return hash;
}


int main() {
    s_path.reset(s_memory.state);
#if CATENAE_SVF_CONTROL_KIND == 3
    catenae::apply_design<0>(s_path, goal());
#endif
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
