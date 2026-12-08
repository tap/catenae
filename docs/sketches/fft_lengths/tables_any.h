// The design's table at a length N = f 2^l with f = 3, 5 or 15 (docs/design/fft_lengths.md,
// section 4), as a sketch: constexpr, so the same statements make a constant (tables.cpp) and a
// table in a caller's storage (mixed.cpp).
//
// Copyright 2026 Timothy Place
//
// Throwaway evidence, as docs/sketches/config-state/ is: nothing in the library is built from it.

#ifndef CATENAE_SKETCH_FFT_LENGTHS_TABLES_ANY_H
#define CATENAE_SKETCH_FFT_LENGTHS_TABLES_ANY_H

#include <cstddef>

#include "fft_srdif.h"
#include "trig_any.h"

namespace sketch {

namespace cd = catenae::detail;
template <typename T>
using srdif = cd::srdif<T>;

/// The post-pass's C_k = (1 + i W_N^k) / 2 for k < N/4, as srdif::fill_post writes them, from the
/// trigonometry at any multiple of 8.
template <typename T>
constexpr void fill_post_any(T* t, std::size_t n) {
    const sketch::split_length sl      = sketch::split(n);
    const std::size_t          quarter = n / 4u;
    const std::size_t          octant  = n / 8u;
    t[0]                               = T(0.5);
    t[1]                               = T(0.5);
    for (std::size_t b = 1u; b <= octant; ++b) {
        const cd::fft_trig::octant_values v = sketch::first_octant(b, sl.l, sl.f);
        t[2u * b]                           = cd::fft_trig::to_sample<T>(cd::fft_trig::halved(v.one_minus_sin));
        t[2u * b + 1u]                      = cd::fft_trig::to_sample<T>(cd::fft_trig::halved(v.cos));
        const std::size_t k                 = quarter - b;
        if (k != b && k > 0u) {
            t[2u * k]      = cd::fft_trig::to_sample<T>(cd::fft_trig::halved(v.one_minus_cos));
            t[2u * k + 1u] = cd::fft_trig::to_sample<T>(cd::fft_trig::halved(v.sin));
        }
    }
}

/// The values of T a mixed length's table holds, in the design's layout: the post-pass's N/2,
/// the module constants (6), and the split-radix kernel's own twiddles at L (small and kernel),
/// read out of the post table as srdif::fill_tables reads its own. The radix-f twiddles are read
/// from the post table as the pass runs; stored, they would be 2 (f - 1) L more.
constexpr std::size_t mixed_table_size(std::size_t n, bool stored_twiddles = false) {
    const sketch::split_length sl = sketch::split(n);
    const std::size_t          l  = (std::size_t{1} << static_cast<unsigned>(sl.l)) / 2u; // M = f L
    return n / 2u + 6u + (srdif<float>::table_size(2u * l) - l) + (stored_twiddles ? 2u * (sl.f - 1u) * l : 0u);
}

/// The design's table at a mixed length n, in the order mixed_table_size counts: constexpr, so the
/// same statements make a constant (tables.cpp) and a table in a caller's storage.
template <typename T>
constexpr void fill_mixed(T* t, std::size_t n) {
    const sketch::split_length sl = sketch::split(n);
    const std::size_t          l  = (n / 2u) / sl.f;
    fill_post_any(t, n);
    T* const k = t + n / 2u; // the module constants: sin 2pi/3, cos and sin 2pi/5 and 4pi/5, zero
    const auto u3 = sl.f % 3u == 0u ? sketch::unit<T>(n / 3u, n) : sketch::unit_value<T>{T(0), T(0)};
    const auto u5 = sl.f % 5u == 0u ? sketch::unit<T>(n / 5u, n) : sketch::unit_value<T>{T(0), T(0)};
    const auto u10 = sl.f % 5u == 0u ? sketch::unit<T>(2u * n / 5u, n) : sketch::unit_value<T>{T(0), T(0)};
    k[0] = u3.s;
    k[1] = u5.c;
    k[2] = u5.s;
    k[3] = u10.c;
    k[4] = u10.s;
    k[5] = T(0);
    // The split-radix kernel's twiddles at L, from this length's post table.
    T* const small_tables = k + 6;
    if (l >= 32u) {
        srdif<T>::fill_kernel(small_tables, 32u, t, n);
    }
    if (l >= 64u) {
        srdif<T>::fill_kernel(small_tables + 12, 64u, t, n);
    }
    if (l >= 128u) {
        srdif<T>::fill_kernel(small_tables + 48, l, t, n);
    }
}

} // namespace sketch

#endif
