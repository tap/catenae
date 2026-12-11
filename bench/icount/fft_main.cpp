/// @file fft_main.cpp
/// @brief The ratchet's FFT workloads: a forward and an inverse transform over 2^20 samples, in
/// every format.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bench/CMakeLists.txt):
//
//   catenae_icount_fft_f32_512    float, N = 512     CATENAE_FFT_T=float, CATENAE_FFT_N=512
//   catenae_icount_fft_f32_2048   float, N = 2048
//   catenae_icount_fft_f64_512    double, N = 512
//   catenae_icount_fft_f32_960    float, N = 960 = 2^6 x 15: the radix-15 pass ahead of the
//                                 split-radix kernel (src/fft_mixed.h), 1,092 frames
//   catenae_icount_fft_f32_1024   float, N = 1024, the power of two above it
//   catenae_icount_fft_q15_512    q15, N = 512: the forward alone, through a static scratch (D38:
//                                 a Q15 spectrum has no inverse)
//   catenae_icount_fft_q31_512    q31, N = 512: the fixed forward and the block-floating inverse
//   catenae_icount_callmax_fft_f32_512  CATENAE_ICOUNT_BRACKET=1: each forward and each inverse
//                                 bracketed by tools/probe/call_marker.h's markers; the count is
//                                 the worst single call (QEMU keys only); and _q31_512 the same
//
// The scenario is DspTap's rfft scenarios' (2^20 samples, a forward and an inverse each frame)
// on catenae's plan and frame. Each frame is filled from xorshift32, transformed both ways, and
// folded into an FNV-1a-64 checksum by the bits of one bin and one sample, so the printed
// checksum fingerprints the arithmetic and the DONE line is the guest's completion marker.

#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "catenae/fft.h"
#include "catenae/sample_format.h"

#ifndef CATENAE_ICOUNT_BRACKET
#define CATENAE_ICOUNT_BRACKET 0
#endif
#ifndef CATENAE_FFT_T
#define CATENAE_FFT_T float
#endif
#ifndef CATENAE_FFT_N
#define CATENAE_FFT_N 512
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    using format                        = CATENAE_FFT_T;
    using sample                        = catenae::storage_t<format>;
    constexpr std::size_t   k_n         = CATENAE_FFT_N;
    constexpr std::size_t   k_frames    = (std::size_t{1} << 20u) / k_n;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    std::uint64_t fold(std::uint64_t hash, sample value) noexcept {
        unsigned char bytes[sizeof(sample)];
        std::memcpy(bytes, &value, sizeof value);
        for (const unsigned char byte : bytes) {
            hash ^= byte;
            hash *= k_fnv_prime;
        }
        return hash;
    }

    // The frame: static, as a workspace would be; a stack this size is not an audio thread's.
    CATENAE_CONSTINIT catenae::complex<sample> s_frame[k_n / 2u + 1u]{};

    /// A 16-bit half in [-1, 1): a float, a double, or the integer at the format's full scale (a
    /// template, so that each format compiles only its own branch).
    template <typename T>
    T from_half(std::uint32_t half) noexcept {
        const auto centred = static_cast<std::int32_t>(half) - 32768;
        if constexpr (std::is_floating_point<T>::value) {
            return static_cast<T>(centred) / T(32768);
        }
        else if constexpr (sizeof(T) == 2u) {
            return static_cast<T>(centred);
        }
        else {
            return T{centred * 65536};
        }
    }

    /// The scratch the build's engine takes for the format: q15's own forward widens its segment
    /// into it, and a back end works in it (catenae::fft_scratch_size); none otherwise.
    template <typename F>
    constexpr std::size_t k_scratch = catenae::fft_scratch_size<F>(k_n);

    /// The forward over the frame, through a static scratch where the engine takes one, in
    /// place otherwise (a template, so that each format compiles only its own branch).
    template <typename F, typename Plan>
    void forward_of(const Plan& plan) noexcept {
        if constexpr (k_scratch<F> > 0u) {
            CATENAE_CONSTINIT static typename Plan::scratch_type scratch[k_scratch<F>]{};
            plan.forward(s_frame, scratch);
        }
        else {
            plan.forward(s_frame);
        }
    }

    /// The inverse over the frame, folded into the hash with its exponent; q15 has none (D38).
    template <typename F, typename Plan>
    std::uint64_t inverse_of(const Plan& plan, std::uint64_t hash, std::size_t f) noexcept {
        if constexpr (std::is_same<F, catenae::q15>::value) {
            static_cast<void>(plan);
            static_cast<void>(f);
            return hash;
        }
        else {
#if CATENAE_ICOUNT_BRACKET
            catenae_call_begin();
#endif
            int e = 0;
            if constexpr (k_scratch<F> > 0u) {
                CATENAE_CONSTINIT static typename Plan::scratch_type scratch[k_scratch<F>]{};
                e = plan.inverse(s_frame, scratch);
            }
            else {
                e = plan.inverse(s_frame);
            }
#if CATENAE_ICOUNT_BRACKET
            catenae_call_end();
#endif
            return fold(hash, s_frame[(f * 5u) % (k_n / 2u)].im) ^ static_cast<std::uint64_t>(e);
        }
    }

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    constexpr auto plan = catenae::fft_plan<format>::of<k_n>(); // N in its type: a static frame
    std::uint64_t  hash = k_fnv_basis;
    std::uint32_t  seed = 0x2545f491u;
    for (std::size_t f = 0; f < k_frames; ++f) {
        for (std::size_t i = 0; i < k_n / 2u; ++i) {
            seed ^= seed << 13u;
            seed ^= seed >> 17u;
            seed ^= seed << 5u;
            // Two 16-bit halves as two samples in [-1, 1).
            s_frame[i] = {from_half<sample>(seed % 65536u), from_half<sample>(seed / 65536u)};
        }
#if CATENAE_ICOUNT_BRACKET
        catenae_call_begin();
#endif
        forward_of<format>(plan);
#if CATENAE_ICOUNT_BRACKET
        catenae_call_end();
#endif
        hash = fold(hash, s_frame[(f * 7u) % (k_n / 2u + 1u)].re);
        hash = inverse_of<format>(plan, hash, f);
    }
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
