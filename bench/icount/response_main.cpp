/// @file response_main.cpp
/// @brief A design read at a frequency in the ratchet (catenae/response.h): what one point of a curve
/// costs, for each kind of design that is read.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv). Each reads one
// design in float at 1000 frequencies from 0 to just under 1/2, folding each reading's bits into a
// checksum; over 1000, its count is a point's, the loop's own dozen instructions with it:
//
//   catenae_icount_response_biquad_f32         CATENAE_RESPONSE_KIND=0: the response of a biquad's
//                                              design of one section
//   catenae_icount_group_delay_biquad_f32      1: its group delay
//   catenae_icount_response_svf_f32            2: the response of a state-variable design of one
//                                              section, a low-pass
//   catenae_icount_group_delay_svf_f32         3: its group delay
//   catenae_icount_response_svf_q31            4: the response of the same in q31, read in float
//   catenae_icount_response_svf_control_f32    5: the response of a controlled low-pass at a control,
//                                              which moves with the frequency
//   catenae_icount_response_fir_63_f32         6: the response of an FIR of 63 taps that do not mirror
//   catenae_icount_group_delay_fir_63_f32      7: its group delay, from its taps
//   catenae_icount_response_fft_fir_64_f32     8: the response of an FFT FIR's design of 65 bins, a
//                                              transform of 128
//
// Each design is one of two, chosen when the program runs, so that no compiler reads it for a constant;
// and a reading is out of line, as a page's call would be.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "catenae/catenae.h"
#include "catenae/compiler.h"

#ifndef CATENAE_RESPONSE_KIND
#define CATENAE_RESPONSE_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr int           k_points    = 1000;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

#if CATENAE_RESPONSE_KIND <= 1
    using design = catenae::biquad_design<float, 1>;

    /// A section of its poles' radius and no more: what is read costs the same whatever the words.
    constexpr design made(float radius) noexcept {
        return design::from_table({{{0.2f, 0.3f, 0.1f, -1.2f * radius, radius * radius}}}, catenae::biquad_numbers{});
    }

    constexpr std::array<design, 2> k_designs = {made(0.8f), made(0.9f)};
#elif CATENAE_RESPONSE_KIND <= 3
    using design = catenae::svf_design<float, 1>;

    /// A low-pass of this g and a damping of 1.4.
    constexpr design made(float g) noexcept {
        return design::from_table({{{g, 1.4f, 0.0f, 0.0f, 1.0f}}}, catenae::svf_numbers{}, 0);
    }

    constexpr std::array<design, 2> k_designs = {made(0.1f), made(0.2f)};
#elif CATENAE_RESPONSE_KIND == 4
    using design = catenae::svf_design<catenae::q31, 1>;

    /// The same words in Q5.26.
    constexpr design made(std::int32_t g) noexcept {
        return design::from_table({{{g, 93952409, 0, 0, std::int32_t{1} << 26}}}, catenae::svf_numbers{}, 0);
    }

    constexpr std::array<design, 2> k_designs = {made(6710886), made(13421773)};
#elif CATENAE_RESPONSE_KIND == 5
    using design = catenae::svf_controlled_design<float, 1>;

    /// A low-pass whose control goes from 20 Hz to 16 kHz at 48 kHz.
    constexpr design made(float damping) noexcept {
        return design::from_table(
            design::inner_type::from_table({{{0.1f, damping, 0.0f, 0.0f, 1.0f}}}, catenae::svf_numbers{}, 0),
            40.0f / 48000.0f, 32000.0f / 48000.0f, 0.06f, 1.0f, catenae::svf_numbers{});
    }

    constexpr std::array<design, 2> k_designs = {made(1.4f), made(0.5f)};
#elif CATENAE_RESPONSE_KIND <= 7
    using design = catenae::fir_design<float, 63, catenae::fir_phase::any>;

    /// Taps that fall away, of no symmetry.
    constexpr design made(float fall) noexcept {
        std::array<float, 63> taps{};
        float                 tap = 1.0f;
        for (float& t : taps) {
            t   = tap;
            tap = tap * fall;
        }
        return design::from_table(taps, {0.0f, 31.0f});
    }

    constexpr std::array<design, 2> k_designs = {made(0.7f), made(-0.6f)};
#else
    using design = catenae::fft_fir_design<float, 65, 64, catenae::fir_phase::any>;

    /// A table of bins: real at DC and Nyquist, and any others between them.
    constexpr design::table_type bins_of(float scale) noexcept {
        design::table_type out{};
        for (std::size_t k = 0; k < out.size(); ++k) {
            const float at = scale * static_cast<float>(k);
            out[k]         = {0.01f - at, k == 0 || k + 1 == out.size() ? 0.0f : at};
        }
        return out;
    }

    constexpr design::table_type    k_low     = bins_of(1e-4f);
    constexpr design::table_type    k_high    = bins_of(2e-4f);
    constexpr std::array<design, 2> k_designs = {
        design::from_table(catenae::table_view<catenae::complex<float>, 65>(k_low), {0.0f, 64.0f}),
        design::from_table(catenae::table_view<catenae::complex<float>, 65>(k_high), {0.0f, 64.0f})};
#endif

    volatile std::uint32_t s_chosen = 0;

    std::uint64_t fold(std::uint64_t hash, float value) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof bits);
        return (hash ^ bits) * k_fnv_prime;
    }

#if CATENAE_RESPONSE_KIND == 1 || CATENAE_RESPONSE_KIND == 3 || CATENAE_RESPONSE_KIND == 7
    CATENAE_NOINLINE float read(const design& d, float f) noexcept {
        return catenae::group_delay_at(d, f);
    }

    std::uint64_t fold_reading(std::uint64_t hash, float delay) noexcept {
        return fold(hash, delay);
    }
#else
    CATENAE_NOINLINE catenae::complex<float> read(const design& d, float f) noexcept {
#if CATENAE_RESPONSE_KIND == 5
        return catenae::response_at(d, catenae::at_control(f), f);
#else
        return catenae::response_at(d, f);
#endif
    }

    std::uint64_t fold_reading(std::uint64_t hash, catenae::complex<float> h) noexcept {
        return fold(fold(hash, h.re), h.im);
    }
#endif

} // namespace


/// What the host key counts, all of it: a point after another. Out of line under any optimizer, its
/// name the one scripts/icount.py toggles on.
extern "C" CATENAE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    const design& d    = k_designs[s_chosen];
    std::uint64_t hash = k_fnv_basis;
    for (int i = 0; i < k_points; ++i) {
        hash = fold_reading(hash, read(d, static_cast<float>(i) * (0.5f / static_cast<float>(k_points))));
    }
    return hash;
}


int main() {
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
