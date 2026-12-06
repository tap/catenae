/// @file converters_main.cpp
/// @brief The synchronous converters in the ratchet: rational's 2/3 stage and chain by 4, the
/// recursive half-band up and down, its guard band filter, bridge each way and the recursive
/// stage by 3 up and down, at economy in three formats (guide: Changing the rate within a family;
/// Between 44.1 and 48 kHz).
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv). Each runs
// 64 stereo frames a call, 1000 calls, from a reset state:
//
//   CATENAE_CONVERTER_KIND   scenario                        the stage
//   0, 1, 2                  two_thirds_f32, _q15, _q31      rational<float, 2, ratio_t<2, 3>>
//   3, 4, 5                  up_by4_f32, _q15, _q31          up_by4<float, 2>: up2, then up2 at twice the rate
//   6, 7, 8                  iir_up2_f32, _q15, _q31         iir_up2<float, 2>, nonlinear in phase
//   9, 10, 11                iir_down2_f32, _q15, _q31       iir_down2<float, 2>
//   12, 13, 14               guard_band_f32, _q15, _q31      guard_band<float, 2, half_band_kind::nonlinear>
//   15, 16, 17               bridge_up_f32, _q15, _q31       bridge_to_48k<float, 2>
//   18, 19, 20               bridge_down_f32, _q15, _q31     bridge_to_44k1<float, 2>
//   21, 22, 23, 24           callmax_two_thirds_f32, callmax_iir_down2_f32, callmax_bridge_up_f32,
//                            callmax_bridge_down_f32: the float stage's worst single call (QEMU keys)
//   27, 28, 29               iir_up3_f32, _q15, _q31         iir_up3<float, 2>, nonlinear in phase
//   30, 31, 32               iir_down3_f32, _q15, _q31       iir_down3<float, 2>
//
// 25 and 26 are no scenario: a kind's format is its number modulo 3, but for the four worst calls.
//
// Each prints a checksum of the first and last value written each call.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/bridge.h"
#include "catenae/compiler.h"
#include "catenae/guard_band.h"
#include "catenae/iir_halfband.h"
#include "catenae/iir_thirdband.h"
#include "catenae/rational_chain.h"
#include "catenae/resample.h"
#include "catenae/stage_traits.h"

#ifndef CATENAE_CONVERTER_KIND
#define CATENAE_CONVERTER_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_blocks    = 1000;
    constexpr std::size_t   k_frames    = 64;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    using two_thirds = catenae::ratio_t<2, 3>;

#if CATENAE_CONVERTER_KIND == 0 || CATENAE_CONVERTER_KIND == 21
    using stage_t = catenae::rational<float, 2, two_thirds>;
#elif CATENAE_CONVERTER_KIND == 1
    using stage_t = catenae::rational<catenae::q15, 2, two_thirds>;
#elif CATENAE_CONVERTER_KIND == 2
    using stage_t = catenae::rational<catenae::q31, 2, two_thirds>;
#elif CATENAE_CONVERTER_KIND == 3
    using stage_t = catenae::up_by4<float, 2>;
#elif CATENAE_CONVERTER_KIND == 4
    using stage_t = catenae::up_by4<catenae::q15, 2>;
#elif CATENAE_CONVERTER_KIND == 5
    using stage_t = catenae::up_by4<catenae::q31, 2>;
#elif CATENAE_CONVERTER_KIND == 6
    using stage_t = catenae::iir_up2<float, 2>;
#elif CATENAE_CONVERTER_KIND == 7
    using stage_t = catenae::iir_up2<catenae::q15, 2>;
#elif CATENAE_CONVERTER_KIND == 8
    using stage_t = catenae::iir_up2<catenae::q31, 2>;
#elif CATENAE_CONVERTER_KIND == 9 || CATENAE_CONVERTER_KIND == 22
    using stage_t = catenae::iir_down2<float, 2>;
#elif CATENAE_CONVERTER_KIND == 10
    using stage_t = catenae::iir_down2<catenae::q15, 2>;
#elif CATENAE_CONVERTER_KIND == 11
    using stage_t = catenae::iir_down2<catenae::q31, 2>;
#elif CATENAE_CONVERTER_KIND == 12
    using stage_t = catenae::guard_band<float, 2, catenae::half_band_kind::nonlinear>;
#elif CATENAE_CONVERTER_KIND == 13
    using stage_t = catenae::guard_band<catenae::q15, 2, catenae::half_band_kind::nonlinear>;
#elif CATENAE_CONVERTER_KIND == 14
    using stage_t = catenae::guard_band<catenae::q31, 2, catenae::half_band_kind::nonlinear>;
#elif CATENAE_CONVERTER_KIND == 15 || CATENAE_CONVERTER_KIND == 23
    using stage_t = catenae::bridge_to_48k<float, 2>;
#elif CATENAE_CONVERTER_KIND == 16
    using stage_t = catenae::bridge_to_48k<catenae::q15, 2>;
#elif CATENAE_CONVERTER_KIND == 17
    using stage_t = catenae::bridge_to_48k<catenae::q31, 2>;
#elif CATENAE_CONVERTER_KIND == 18 || CATENAE_CONVERTER_KIND == 24
    using stage_t = catenae::bridge_to_44k1<float, 2>;
#elif CATENAE_CONVERTER_KIND == 19
    using stage_t = catenae::bridge_to_44k1<catenae::q15, 2>;
#elif CATENAE_CONVERTER_KIND == 20
    using stage_t = catenae::bridge_to_44k1<catenae::q31, 2>;
#elif CATENAE_CONVERTER_KIND == 27
    using stage_t = catenae::iir_up3<float, 2>;
#elif CATENAE_CONVERTER_KIND == 28
    using stage_t = catenae::iir_up3<catenae::q15, 2>;
#elif CATENAE_CONVERTER_KIND == 29
    using stage_t = catenae::iir_up3<catenae::q31, 2>;
#elif CATENAE_CONVERTER_KIND == 30
    using stage_t = catenae::iir_down3<float, 2>;
#elif CATENAE_CONVERTER_KIND == 31
    using stage_t = catenae::iir_down3<catenae::q15, 2>;
#elif CATENAE_CONVERTER_KIND == 32
    using stage_t = catenae::iir_down3<catenae::q31, 2>;
#else
#error "CATENAE_CONVERTER_KIND: 0 to 20 and 27 to 32 nine converters in float, Q15 and Q31, 21 to 24 four worst calls"
#endif

    constexpr bool k_callmax = CATENAE_CONVERTER_KIND >= 21 && CATENAE_CONVERTER_KIND <= 24;

// The format: float, Q15 and Q31 in turn, and float for each worst call.
#if (CATENAE_CONVERTER_KIND >= 21 && CATENAE_CONVERTER_KIND <= 24) || CATENAE_CONVERTER_KIND % 3 == 0
#define CATENAE_CONVERTER_FORMAT 0
#elif CATENAE_CONVERTER_KIND % 3 == 1
#define CATENAE_CONVERTER_FORMAT 1
#else
#define CATENAE_CONVERTER_FORMAT 2
#endif

    constexpr stage_t k_stage{};
    using value                 = typename stage_t::input_port::value_type;
    constexpr std::size_t k_out = stage_t::max_outputs_for(k_frames);

    CATENAE_CONSTINIT catenae::state_of<stage_t> s_state{};
    CATENAE_CONSTINIT catenae::workspace_of<stage_t> s_work{};

    /// A value from 24 random bits, about -0.5 to 0.5 of full scale.
    value sample(std::uint32_t bits) noexcept {
#if CATENAE_CONVERTER_FORMAT == 1
        return static_cast<std::int16_t>(static_cast<std::int32_t>(bits >> 9) - 16384);
#elif CATENAE_CONVERTER_FORMAT == 2
        return (static_cast<std::int32_t>(bits) - 8388608) * 128;
#else
        return static_cast<float>(bits) / 16777216.0f - 0.5f;
#endif
    }

    /// A stage that rests at zero has no reset: its zeroed .bss state is its rest (D49).
    template <typename Stage>
    void reset_stage(const Stage& stage, catenae::state_of<Stage>& st) noexcept {
        if constexpr (catenae::stage_traits<Stage>::rests_at_zero) {
            static_cast<void>(stage);
            static_cast<void>(st);
        }
        else {
            stage.reset(st);
        }
    }

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<value, k_frames * 2> in{};
    std::array<value, k_out * 2>    out{};
    std::uint64_t                   hash = k_fnv_basis;
    std::uint32_t                   seed = 1;
    for (int block = 0; block < k_blocks; ++block) {
        for (value& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = sample(seed / 256u);
        }
        if constexpr (k_callmax) {
            catenae_call_begin();
        }
        const std::size_t made =
            k_stage.run(s_state, s_work, catenae::span<const value>(in), catenae::span<value>(out));
        if constexpr (k_callmax) {
            catenae_call_end();
        }
        for (const std::size_t at : {std::size_t{0}, made * 2 - 1}) {
            std::uint64_t bits = 0;
            std::memcpy(&bits, &out[at], sizeof out[at]);
            hash ^= bits;
            hash *= k_fnv_prime;
        }
    }
    return hash;
}


int main() {
    reset_stage(k_stage, s_state);
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
