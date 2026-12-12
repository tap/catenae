/// @file fft_fir_main.cpp
/// @brief The FFT FIR in the ratchet: the 255-tap low-pass of examples/long_filter.h in a
/// callback by fast convolution and frame by frame, the worst single callback, and what its
/// design's from_taps() costs (guide: Long filters).
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv):
//
//   catenae_icount_fft_fir_f32           CATENAE_FFT_FIR_KIND=0: example::long_filter, the FFT FIR
//                                        in steady<>, stereo
//   catenae_icount_fir_f32_255           1: example::long_direct, the same taps frame by frame
//   catenae_icount_callmax_fft_fir_f32   0 with CATENAE_ICOUNT_BRACKET=1: each callback bracketed
//                                        by tools/probe/call_marker.h's markers; the count is the
//                                        worst single callback, the one that completes a hop
//                                        (QEMU keys only)
//   catenae_icount_callmax_design_fft_fir_f32_255  2: the spectrum's from_taps() from the ROM taps,
//                                        bracketed: one double transform of 512 (QEMU keys only)
//   catenae_icount_fft_fir_q31           3: the same filter in Q31, its spectrum the ROM one in
//                                        Q2.29, converted while this file compiles; in steady<>
//   catenae_icount_callmax_fft_fir_q31   3 with CATENAE_ICOUNT_BRACKET=1 (QEMU keys only)
//
// Each but the from_taps() runs 1000 callbacks of 64 stereo frames of noise and folds the first and
// last value each callback writes into a checksum; every design is a table.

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
#include "catenae/fft_fir.h"
#include "catenae/steady.h"
#include "catenae/table_view.h"
#include "long_filter.h"

#ifndef CATENAE_FFT_FIR_KIND
#define CATENAE_FFT_FIR_KIND 0
#endif
#ifndef CATENAE_ICOUNT_BRACKET
#define CATENAE_ICOUNT_BRACKET 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

#if CATENAE_FFT_FIR_KIND != 2 // the from_taps() reads no noise
    /// Noise from a 32-bit word: within [-0.5, 0.5) in float, within half of full scale in Q31 (a
    /// template, so that each format compiles only its own branch).
    template <typename V>
    V noise_of(std::uint32_t seed) noexcept {
        if constexpr (std::is_floating_point<V>::value) {
            return static_cast<V>(seed / 256u) / 16777216.0f - 0.5f;
        }
        else {
            return static_cast<V>(seed / 2u) - 1073741824;
        }
    }
#endif

    /// The hash and one 32-bit value's bits, a float's or an integer's.
    template <typename V>
    std::uint64_t fold(std::uint64_t hash, V value) noexcept {
        static_assert(sizeof(V) == 4u, "a 32-bit value");
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof bits);
        hash ^= bits;
        hash *= k_fnv_prime;
        return hash;
    }

#if CATENAE_FFT_FIR_KIND == 2
    using design_t = catenae::fft_fir_design<float, 255, 256>;
    CATENAE_CONSTINIT design_t::table_type s_table{};
    CATENAE_CONSTINIT std::array<catenae::complex<double>, design_t::workspace_size> s_work{};
#else
    constexpr int k_blocks = 1000;
#if CATENAE_FFT_FIR_KIND == 0
    constexpr auto& k_path = example::long_filter;
#elif CATENAE_FFT_FIR_KIND == 1
    constexpr auto& k_path = example::long_direct;
#elif CATENAE_FFT_FIR_KIND == 3
    /// One part of the ROM spectrum (the taps' forward times 1/256) in the q31 design's Q2.29: times
    /// 256 2^29, rounded half away from zero. The low-pass's values are well inside the format, and
    /// one that were not would not be a constant expression.
    constexpr std::int32_t q2_29(float part) noexcept {
        const double scaled = static_cast<double>(part) * 256.0 * 536870912.0;
        return static_cast<std::int32_t>(scaled < 0.0 ? scaled - 0.5 : scaled + 0.5);
    }

    /// The ROM spectrum as the q31 design's table.
    constexpr std::array<catenae::complex<std::int32_t>, 257> q31_spectrum() noexcept {
        std::array<catenae::complex<std::int32_t>, 257> t{};
        for (std::size_t k = 0; k < t.size(); ++k) {
            t[k] = {q2_29(example::long_lowpass_spectrum[k].re), q2_29(example::long_lowpass_spectrum[k].im)};
        }
        return t;
    }

    constexpr std::array<catenae::complex<std::int32_t>, 257> k_q31_table = q31_spectrum();
    constexpr auto k_q31_design = catenae::fft_fir_design<catenae::q31, 255, 256>::from_table(
        catenae::table_view<catenae::complex<std::int32_t>, 257>(k_q31_table));
    constexpr auto k_path = catenae::chain(
        catenae::steady<catenae::fft_fir<catenae::q31, 2, 255>>{catenae::fft_fir<catenae::q31, 2, 255>{k_q31_design}});
#else
#error "CATENAE_FFT_FIR_KIND: 0 the FFT FIR, 1 the direct form, 2 the spectrum's from_taps() or 3 in Q31"
#endif
    using path_t = std::remove_cv_t<std::remove_reference_t<decltype(k_path)>>;
    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};
#endif

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
#if CATENAE_FFT_FIR_KIND == 2
    catenae_call_begin();
    const auto made =
        design_t::from_taps(example::long_lowpass, catenae::span<design_t::bin_type, design_t::bins>(s_table),
                            catenae::span<catenae::complex<double>, design_t::workspace_size>(s_work));
    catenae_call_end();
    if (made) {
        for (const catenae::complex<float>& b : made->table()) {
            hash = fold(fold(hash, b.re), b.im);
        }
    }
#else
    using value = std::conditional_t<CATENAE_FFT_FIR_KIND == 3, std::int32_t, float>;
    std::array<value, 64 * 2> in{};
    std::array<value, 64 * 2> out{};
    std::uint32_t             seed = 0x2545f491u;
    k_path.reset(s_memory.state);
    for (int block = 0; block < k_blocks; ++block) {
        for (value& v : in) {
            seed ^= seed << 13u;
            seed ^= seed >> 17u;
            seed ^= seed << 5u;
            v = noise_of<value>(seed);
        }
#if CATENAE_ICOUNT_BRACKET
        catenae_call_begin();
#endif
        k_path.process(s_memory, in, out);
#if CATENAE_ICOUNT_BRACKET
        catenae_call_end();
#endif
        hash = fold(fold(hash, out[0]), out[out.size() - 1]);
    }
#endif
    return hash;
}


int main() {
    const std::uint64_t hash = catenae_host_counted();
    // Two 32-bit halves: newlib's <inttypes.h> has no PRIx64.
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=%d checksum=%08" PRIx32 "%08" PRIx32 "\n", hash != k_fnv_basis ? 1 : 0, high,
                low);
    return 0;
}
