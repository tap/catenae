// The design's trigonometry (docs/design/fft_lengths.md, section 3), as a sketch: src/fft_trig.h's
// first_octant with its angle divided by an odd factor f, so theta = 2 pi k / (f 2^L). At f = 1 it
// is the library's statements; trig.cpp checks that, bit for bit, and measures the rest.
//
// Copyright 2026 Timothy Place
//
// Throwaway evidence, as docs/sketches/config-state/ is: nothing in the library is built from it.

#ifndef CATENAE_SKETCH_FFT_LENGTHS_TRIG_ANY_H
#define CATENAE_SKETCH_FFT_LENGTHS_TRIG_ANY_H

#include <cstddef>
#include <cstdint>

#include "fft_trig.h"

namespace sketch {

namespace ft = catenae::detail::fft_trig;

/// A 128-bit value hi:lo divided by d < 2^28, floor, in 64-bit words only (as the library's
/// trigonometry, which uses no __int128).
struct u128 {
    std::uint64_t hi;
    std::uint64_t lo;
};

constexpr u128 divided(u128 v, std::uint64_t d) noexcept {
    const std::uint64_t qh = v.hi / d;
    const std::uint64_t r  = v.hi % d;
    const std::uint64_t t1 = (r << 32u) | (v.lo >> 32u);
    const std::uint64_t q1 = t1 / d;
    const std::uint64_t r1 = t1 % d;
    const std::uint64_t t0 = (r1 << 32u) | (v.lo & 0xffffffffu);
    const std::uint64_t q0 = t0 / d;
    return {qh, (q1 << 32u) | q0};
}

/// The four values at theta = 2 pi k / (f 2^log2n), f odd.
/// @pre 0 <= k <= f 2^log2n / 8, 3 <= log2n <= 33, 1 <= f < 2^28.
constexpr ft::octant_values first_octant(std::uint64_t k, int log2n, std::uint64_t f) noexcept {
    if (k == 0u) {
        return {{std::uint64_t{1} << 63u, -63}, {0u, 0}, {0u, 0}, {std::uint64_t{1} << 63u, -63}};
    }
    constexpr ft::maclaurin c = ft::make_maclaurin();
    // P = k (2 pi 2^61), exact in 128 bits; Q = floor(P / f); theta = Q 2^-(61 + log2n).
    const u128          p{ft::mul_hi(k, ft::k_two_pi_q61), k * ft::k_two_pi_q61};
    const u128          q    = f == 1u ? p : divided(p, f);
    const std::uint64_t p_hi = q.hi;
    const std::uint64_t p_lo = q.lo;
    // From here, the library's statements with Q for P.
    const auto          s       = static_cast<unsigned>(log2n - 3);
    const std::uint64_t theta_q = s == 0u ? p_lo : (p_lo >> s) | (p_hi << (64u - s));
    ft::wide_real       theta{};
    if (p_hi != 0u) {
        const auto z = static_cast<unsigned>(ft::leading_zeros(p_hi));
        theta = {z == 0u ? p_hi : (p_hi << z) | (p_lo >> (64u - z)), 64 - static_cast<int>(z) - 61 - log2n};
    }
    else {
        theta = ft::normalized(p_lo, -61 - log2n);
    }
    const std::uint64_t y  = ft::mul_hi(theta_q, theta_q);
    std::uint64_t       tc = c.cos_c[10];
    for (std::size_t j = 9u; j >= 1u; --j) {
        tc = c.cos_c[j] - ft::mul_hi(y, tc);
    }
    std::uint64_t ts = c.sin_c[9];
    for (std::size_t j = 8u; j >= 1u; --j) {
        ts = c.sin_c[j] - ft::mul_hi(y, ts);
    }
    const std::uint64_t cos_q   = std::uint64_t{0} - ft::mul_hi(y, tc);
    const std::uint64_t sinc_q  = std::uint64_t{0} - ft::mul_hi(y, ts);
    const std::uint64_t sin_abs = ft::mul_hi(theta_q, sinc_q);
    const ft::wide_real y_rel   = ft::normalized(ft::mul_hi(theta.m, theta.m), 2 * theta.e + 64);
    ft::octant_values   r{};
    r.cos           = {cos_q, -64};
    r.sin           = ft::normalized(ft::mul_hi(theta.m, sinc_q), theta.e);
    r.one_minus_cos = ft::normalized(ft::mul_hi(y_rel.m, tc), y_rel.e);
    r.one_minus_sin = ft::normalized(std::uint64_t{0} - sin_abs, -64);
    return r;
}

/// N = f 2^l split: the odd factor and the power of two.
struct split_length {
    std::uint64_t f;
    int           l;
};

constexpr split_length split(std::size_t n) noexcept {
    split_length s{n, 0};
    while ((s.f & 1u) == 0u) {
        s.f >>= 1u;
        ++s.l;
    }
    return s;
}

/// cos and sin of 2 pi k / n, n a multiple of 8, by the octant's symmetries, each rounded once
/// from its 64-bit mantissa: what the design's tables hold for the radix-f stage.
template <typename T>
struct unit_value {
    T c;
    T s;
};

template <typename T>
constexpr unit_value<T> unit(std::size_t k, std::size_t n) noexcept {
    const split_length  sl  = split(n);
    const std::size_t   kk  = k % n;
    const std::size_t   q   = kk / (n / 4u); // quadrant
    const std::size_t   r   = kk % (n / 4u);
    const std::size_t   oct = n / 8u;
    T                   c{};
    T                   s{};
    if (r <= oct) {
        const ft::octant_values v = first_octant(r, sl.l, sl.f);
        c                         = ft::to_sample<T>(v.cos);
        s                         = ft::to_sample<T>(v.sin);
    }
    else {
        const ft::octant_values v = first_octant(n / 4u - r, sl.l, sl.f);
        c                         = ft::to_sample<T>(v.sin);
        s                         = ft::to_sample<T>(v.cos);
    }
    for (std::size_t i = 0u; i < q; ++i) { // times i
        const T t0 = c;
        c          = -s;
        s          = t0;
    }
    return {c, s};
}

} // namespace sketch

#endif
