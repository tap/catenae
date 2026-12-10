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
// sections, made by make() before the count, over a range from 8 octaves below half the rate to
// 3, so from 2^-7 of Nyquist to 2^-2; it rests at 2^-4. Each scenario runs 200 calls of 64
// frames through a chain of one, the control given by its stage and unit, the audio half its
// format's full scale from a linear congruential sequence and the control computed before the
// count. Each prints a checksum of the first and last value written each call.

#include <array>
#include <cinttypes>
#include <cmath>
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

    /// The low-pass at `frequency` cycles per sample, two sections of Butterworth's.
    spec lowpass(double frequency) noexcept {
        return spec{}
            .with_response(catenae::svf_response::lowpass)
            .with_frequency(static_cast<real>(frequency))
            .with_q(static_cast<real>(0.7071));
    }

#if CATENAE_SVF_CONTROL_KIND == 3
    using stage = catenae::svf<sample, k_ch, 2>;

    /// The designed filter at the rest corner, which a design of 16,384 frames' ramp replaces.
    stage made() noexcept {
        const auto d = catenae::svf_design<sample, 2>::make(lowpass(0.03125));
        return stage{*d};
    }

    /// What the long ramp goes to: the low-pass at 2^-3 of the rate.
    catenae::svf_design<sample, 2> goal() noexcept {
        auto d = *catenae::svf_design<sample, 2>::make(lowpass(0.125));
        return d.with_ramp_frames(16384);
    }
#else
    using stage        = catenae::svf<sample, k_ch, 2, catenae::svf_control::frequency>;
    using control_type = catenae::svf_controlled_design<sample, 2>::control_type;

    /// The controlled low-pass over 2^-8 to 2^-3 of the rate, resting at 2^-5.
    stage made() noexcept {
        const auto d = catenae::svf_controlled_design<sample, 2>::make(
            lowpass(0.03125), catenae::svf_control_range<sample>{}
                                  .with_lowest_frequency(static_cast<real>(0.00390625))
                                  .with_highest_frequency(static_cast<real>(0.125)));
        return stage{*d};
    }

    /// A fraction of Nyquist as the control's value: itself, or a q31 word in fixed point. A
    /// template, so that the branch a format does not take is not compiled for it.
    template <typename T>
    T control_as(double fraction) noexcept {
        if constexpr (std::is_same<T, float>::value) {
            return static_cast<T>(fraction);
        }
        else {
            const long long word = std::llround(fraction * 2147483648.0); // not T's own type anywhere
            return static_cast<T>(word);
        }
    }

    std::array<control_type, k_frames * k_calls> s_control{}; // computed before the count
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
#else
    for (std::size_t n = 0; n < s_control.size(); ++n) {
#if CATENAE_SVF_CONTROL_KIND == 0
        const double phase  = static_cast<double>(n % 19200) / 9600.0; // 0 to 2
        const double rising = phase < 1.0 ? phase : 2.0 - phase;
        s_control[n]        = control_as<control_type>(std::exp2(-7.0 + 5.0 * rising));
#elif CATENAE_SVF_CONTROL_KIND == 1
        s_control[n] =
            control_as<control_type>(std::exp2(-3.0 + std::sin(0.78539816339744831 * static_cast<double>(n))));
#else
        s_control[n] = control_as<control_type>(0.0625);
#endif
    }
#endif
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
