/// @file fft_fixed.h
/// @brief The fixed-point real FFT engine: one int32 radix-4 kernel of length N/2 for Q15 and Q31.
// Copyright 2026 Timothy Place and the catenae contributors
//
// Ported from DspTap's detail::fixed_point_rdft and fft_arith<std::int32_t>
// (include/tap/dsp/fft/fixed_point.h, fft_arith.h, tables.h; NOTICE.md). A private header of the
// compiled core, instantiated in fft_fixed.cpp.
//
// What changed in the port.
//  - The buffer is D25's frame of N/2 + 1 values of complex<int32_t> (PLAN.md section 5.2), not
//    N scalars: DspTap's interleaved a[2k], a[2k + 1] are entry k's re and im, and its Nyquist
//    in a[1] is entry 0's imaginary part while the kernel runs. The forward writes the Nyquist
//    bin to entry N/2 with zero imaginary parts at DC and Nyquist.
//  - The sign is exp(-i 2 pi k n / N). DspTap's engine is exp(+i); this one runs its arithmetic
//    unchanged and conjugates only where that is exact. The forward's post-pass stores each
//    imaginary part as the subtraction with its operands exchanged, -(x - y) = y - x, which
//    agrees with DspTap's conjugated output in every bit (no sum reaches the rail: the bounds
//    below), and negates bin N/4, which the pass does not touch. The inverse negates the
//    imaginary parts it is given before DspTap's statements read them, because the block's
//    headroom and each product's rounding (half up) are not symmetric under negation.
//  - Q15's widened block is the caller's scratch, N/2 values of complex<int32_t>, not a buffer
//    of the engine's own: the plans are constants shared by any number of threads (CAT-FFT-006),
//    and no transform has a buffer of its own. The narrowing pass unpacks into the frame and
//    conjugates there, after the narrow, so Q15's bits are DspTap's conjugated too.
//  - The permutation is the floating engine's table-free one (fft_srdif.h, Gold and Rader's
//    reverse-carry counter): the same swaps as DspTap's index table, so the same bits.
//  - The tables are constants of the core in ROM (fft_fixed.cpp), built by constexpr statements
//    from the integer trigonometry of fft_trig.h, not from libm: each Q1.30 value is the
//    64-bit-mantissa cos or sin rounded once, half away from zero, which DspTap's tables equal at
//    every length to 65536 (DspTap measured every entry at least 2.79e-5 LSB from a rounding
//    boundary; fft_trig's mantissa is within 2^-58 of the exact value).
//
// Implemented from the published literature only (DspTap's citations, carried):
//   P. D. Welch, "A fixed-point fast Fourier transform error analysis," IEEE Trans. Audio
//     Electroacoust. AU-17(2), 1969: the per-stage scaling and the noise model.
//   A. V. Oppenheim and C. J. Weinstein, "Effects of finite register length in digital
//     filtering and the fast Fourier transform," Proc. IEEE 60(8), 1972.
//   A. V. Oppenheim and R. W. Schafer, Discrete-Time Signal Processing, 3rd ed., sec. 9.7:
//     block floating point.
//   J. W. Cooley, P. A. W. Lewis and P. D. Welch, J. Sound Vib. 12(3), 1970, and H. V. Sorensen,
//     D. L. Jones, M. T. Heideman and C. S. Burrus, IEEE Trans. ASSP 35(6), 1987: the real
//     transform through a half-length complex one, its post-pass and pre-pass.
//   B. Gold and C. M. Rader, Digital Processing of Signals, 1969: the reverse-carry counter.
//
// The arithmetic (DspTap's fft_arith<std::int32_t>, its docstrings this engine's
// specification): twiddles are Q1.30 (1.0 = 2^30 is representable); mul is int32 x Q1.30 in
// int64, then one rounding half up at bit 30 and saturation; add and sub are int64 then
// saturated, never wrapping; shr_round is x 2^-b rounded half up; headroom is the block's common
// redundant sign bits (31 for an all-zero block). A complex product is two roundings per output
// component; there is no fused form.
//
// The scaling (shift before butterfly). The fixed policy shifts each stage's inputs by the
// stage's growth, 2 bits per radix-4 stage, 1 for the radix-2 stage, 1 before the real pass, and
// Q31 one bit more before the first stage (its pre-shift: Q0.31 has no guard bits); Q15 runs in
// Q2.29, its two guard bits covering the growth. Under that order the complex magnitude never
// exceeds sqrt(2) of full scale plus half an LSB a rounding: 2^29.5 for Q15, 2^30.5 for Q31 with
// its pre-shift. The forward's exponent is log2 N for Q15 and log2 N + 1 for Q31, constants of
// the length. The block-floating policy (the Q31 inverse) reads the block's headroom before each
// stage and shifts by growth + 1 - headroom, clamped to [0, what the fixed policy has shifted by
// that stage], so its exponent is at most the fixed one and one bit is never consumed.
#ifndef CATENAE_SRC_FFT_FIXED_H
#define CATENAE_SRC_FFT_FIXED_H

#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/detail/abi.h"
#include "catenae/detail/convert.h"
#include "catenae/detail/shift.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "fft_trig.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            /// The fixed-point engine's tables and transforms over D25's frame of complex<int32_t>.
            struct fixed_fft {
                using cx = complex<std::int32_t>;

                // ---- the tables ----

                /// The kernel's twiddles a length-n transform reads: W_M^k for k < 3M/4, M = n/2,
                /// none below M = 8 (no radix-4 stage there rotates).
                static constexpr std::size_t twiddle_count(std::size_t n) noexcept {
                    const std::size_t m = n / 2u;
                    return m >= 8u ? 3u * m / 4u : 0u;
                }
                /// The post-pass's coefficients: C_k for k < n/4.
                static constexpr std::size_t post_count(std::size_t n) noexcept { return n / 4u; }
                /// The int32 values of a length-n table: the twiddles, then the post-pass, each
                /// complex value as (re, im).
                static constexpr std::size_t table_size(std::size_t n) noexcept {
                    return 2u * (twiddle_count(n) + post_count(n));
                }

                static constexpr int log2_of(std::size_t n) noexcept {
                    int l = 0;
                    while ((std::size_t{1} << static_cast<unsigned>(l)) < n) {
                        ++l;
                    }
                    return l;
                }

                /// round(v 2^frac), half away from zero, for a value v in [0, 1] of fft_trig's.
                static constexpr std::int32_t to_q(fft_trig::wide_real v, int frac) noexcept {
                    if (v.m == 0u) {
                        return 0;
                    }
                    // v 2^frac = m 2^(e + frac); e + frac < 0 for every value at most 1.
                    const int s = -(v.e + frac);
                    if (s > 64) {
                        return 0;
                    }
                    if (s == 64) {
                        return static_cast<std::int32_t>(v.m >> 63u); // a half rounds up
                    }
                    const auto          su   = static_cast<unsigned>(s);
                    const std::uint64_t kept = v.m >> su;
                    const std::uint64_t half = (v.m >> (su - 1u)) & 1u;
                    return static_cast<std::int32_t>(kept + half);
                }

                /// The twiddles' other octants from the first, by the circle's exact symmetries
                /// (exp(+i), Q1.30): the values fill_tables computes first, reflected.
                template <typename Table>
                static constexpr void fill_twiddle_octants(const Table& t, std::size_t n) noexcept {
                    const std::size_t m  = n / 2u;
                    const std::size_t tw = twiddle_count(n);
                    if (tw == 0u) {
                        return;
                    }
                    const std::size_t m_octant  = m / 8u;
                    const std::size_t m_quarter = m / 4u;
                    const std::size_t m_half    = m / 2u;
                    for (std::size_t k = m_octant + 1u; k <= m_quarter; ++k) { // i conj(W^(M/4 - k))
                        const std::size_t j = m_quarter - k;
                        t.set(2u * k, t.get(2u * j + 1u));
                        t.set(2u * k + 1u, t.get(2u * j));
                    }
                    for (std::size_t k = m_quarter + 1u; k <= m_half && k < tw; ++k) { // -conj(W^(M/2 - k))
                        const std::size_t j = m_half - k;
                        t.set(2u * k, -t.get(2u * j));
                        t.set(2u * k + 1u, t.get(2u * j + 1u));
                    }
                    for (std::size_t k = m_half + 1u; k < tw; ++k) { // conj(W^(M - k))
                        const std::size_t j = m - k;
                        t.set(2u * k, t.get(2u * j));
                        t.set(2u * k + 1u, -t.get(2u * j + 1u));
                    }
                }

                /// Builds the length-n table into t (table_size(n) values, through its get and
                /// set): DspTap's make_twiddle_table for k < 3M/4 and make_real_post_pass_table,
                /// from fft_trig's first octant. Constexpr: the same statements make a constant
                /// and a table in a caller's storage.
                template <typename Table>
                static constexpr void fill_tables(const Table& t, std::size_t n) noexcept {
                    const std::size_t      m       = n / 2u;
                    const std::size_t      tw      = twiddle_count(n);
                    const std::size_t      c       = 2u * tw; // the post-pass's first value
                    const std::size_t      quarter = n / 4u;
                    const std::size_t      octant  = n / 8u;
                    constexpr std::int32_t half    = k_half_q30;
                    // The first octant of theta_k = 2 pi k / n, each angle evaluated once: the
                    // post-pass's C_k = ((1 - sin theta_k) / 2, cos theta_k / 2) at every k, and at
                    // even k the kernel's W_M^(k/2) = (cos, sin) of 2 pi (k/2) / M, the same angle.
                    if (n >= 8u) {
                        const int         ln       = log2_of(n);
                        const std::size_t m_octant = m / 8u;
                        for (std::size_t k = 0u; k <= octant && k < quarter; ++k) {
                            const fft_trig::octant_values v = fft_trig::first_octant(k, ln);
                            t.set(c + 2u * k + 1u, to_q(fft_trig::halved(v.cos), 30));
                            t.set(c + 2u * k, k == octant ? t.get(c + 2u * k + 1u) : to_q(fft_trig::halved(v.sin), 30));
                            if (tw > 0u && k % 2u == 0u && k / 2u <= m_octant) {
                                const std::size_t j = k / 2u;
                                t.set(2u * j, to_q(v.cos, 30));
                                t.set(2u * j + 1u, j == m_octant ? t.get(2u * j) : to_q(v.sin, 30));
                            }
                        }
                    }
                    else {
                        t.set(c, 0);         // sin 0 / 2
                        t.set(c + 1u, half); // cos 0 / 2
                    }
                    fill_twiddle_octants(t, n);
                    // The post-pass's second octant, sin and cos exchanged, then its real parts.
                    for (std::size_t k = octant + 1u; k < quarter; ++k) {
                        const std::size_t j = quarter - k;
                        t.set(c + 2u * k, t.get(c + 2u * j + 1u));
                        t.set(c + 2u * k + 1u, t.get(c + 2u * j));
                    }
                    for (std::size_t k = 0u; k < quarter; ++k) {
                        t.set(c + 2u * k, half - t.get(c + 2u * k));
                    }
                }

                // ---- the arithmetic (DspTap's fft_arith<std::int32_t>) ----

                /// 1/2 in Q1.30, and the rounding term of a product's shift by 30.
                static constexpr std::int32_t k_half_q30 = 536870912;

                static std::int32_t sat(std::int64_t v) noexcept { return clamp_sat<std::int32_t>(v); }

                /// x w in Q1.30: one rounding half up at bit 30, saturated.
                static std::int32_t mul(std::int32_t x, std::int32_t w) noexcept {
                    const std::int64_t p = static_cast<std::int64_t>(x) * static_cast<std::int64_t>(w);
                    return sat(shift_right(p + std::int64_t{k_half_q30}, 30));
                }
                static std::int32_t add(std::int32_t a, std::int32_t b) noexcept {
                    return sat(static_cast<std::int64_t>(a) + static_cast<std::int64_t>(b));
                }
                static std::int32_t sub(std::int32_t a, std::int32_t b) noexcept {
                    return sat(static_cast<std::int64_t>(a) - static_cast<std::int64_t>(b));
                }
                /// x 2^-bits, rounded half up; bits from 0 to 31.
                static std::int32_t shr_round(std::int32_t x, int bits) noexcept {
                    if (bits == 0) {
                        return x;
                    }
                    const std::int64_t r = shift_left(std::int64_t{1}, bits - 1);
                    return narrow<std::int32_t>(shift_right(static_cast<std::int64_t>(x) + r, bits));
                }
                /// -x, saturated: -2^31 becomes 2^31 - 1.
                static std::int32_t neg(std::int32_t x) noexcept { return sat(-static_cast<std::int64_t>(x)); }

                /// The redundant sign bits every value of the m entries shares: 31 for none or zero.
                static int headroom(const cx* a, std::size_t m) noexcept {
                    std::uint32_t mags = 0u;
                    for (std::size_t i = 0u; i < m; ++i) {
                        for (const std::int32_t x : {a[i].re, a[i].im}) {
                            const auto u = static_cast<std::uint32_t>(x);
                            mags |= x < 0 ? ~u : u; // the one's-complement magnitude
                        }
                    }
                    if (mags == 0u) {
                        return 31;
                    }
                    return fft_trig::leading_zeros(std::uint64_t{mags}) - 33;
                }

                /// The shift before a stage of `growth` bits: the fixed policy's cum - e, or under
                /// block floating what the headroom asks, clamped to [0, cum - e].
                template <bool BlockFloating>
                static int stage_shift(const cx* a, std::size_t m, int growth, int e, int cum) noexcept {
                    const int cap = cum - e;
                    if constexpr (BlockFloating) {
                        const int want = growth + 1 - headroom(a, m);
                        return want < 0 ? 0 : (want > cap ? cap : want);
                    }
                    else {
                        static_cast<void>(a);
                        static_cast<void>(m);
                        static_cast<void>(growth);
                        return cap;
                    }
                }

                /// shr_round every value of the m entries by bits; returns bits.
                static int shift_block(cx* a, std::size_t m, int bits) noexcept {
                    if (bits > 0) {
                        for (std::size_t i = 0u; i < m; ++i) {
                            a[i] = {shr_round(a[i].re, bits), shr_round(a[i].im, bits)};
                        }
                    }
                    return bits;
                }

                /// x by (wr + i wi), or by its conjugate when Inverse: two roundings a component.
                template <bool Inverse>
                static void rotate(std::int32_t& xr, std::int32_t& xi, std::int32_t wr, std::int32_t wi) noexcept {
                    const std::int32_t rr = mul(xr, wr);
                    const std::int32_t ii = mul(xi, wi);
                    const std::int32_t ri = mul(xr, wi);
                    const std::int32_t ir = mul(xi, wr);
                    if constexpr (Inverse) {
                        xr = add(rr, ii);
                        xi = sub(ir, ri);
                    }
                    else {
                        xr = sub(rr, ii);
                        xi = add(ri, ir);
                    }
                }

                // ---- the kernel ----

                /// One radix-4 DIF stage over sub-transforms of `span` values, inputs shifted by
                /// `shift` first; y1 and y2 placed for a plain bit reversal (DspTap's order).
                template <bool Inverse, typename Coefficients>
                static void radix4_stage(const Coefficients& w, cx* a, std::size_t m, std::size_t span,
                                         std::size_t stride, int shift) noexcept {
                    const std::size_t quarter = span / 4u;
                    for (std::size_t block = 0u; block < m; block += span) {
                        for (std::size_t q = 0u; q < quarter; ++q) {
                            cx* const p0 = a + block + q;
                            cx* const p1 = p0 + quarter;
                            cx* const p2 = p1 + quarter;
                            cx* const p3 = p2 + quarter;

                            const std::int32_t a0r = shr_round(p0->re, shift);
                            const std::int32_t a0i = shr_round(p0->im, shift);
                            const std::int32_t a1r = shr_round(p1->re, shift);
                            const std::int32_t a1i = shr_round(p1->im, shift);
                            const std::int32_t a2r = shr_round(p2->re, shift);
                            const std::int32_t a2i = shr_round(p2->im, shift);
                            const std::int32_t a3r = shr_round(p3->re, shift);
                            const std::int32_t a3i = shr_round(p3->im, shift);

                            const std::int32_t t0r = add(a0r, a2r);
                            const std::int32_t t0i = add(a0i, a2i);
                            const std::int32_t t1r = sub(a0r, a2r);
                            const std::int32_t t1i = sub(a0i, a2i);
                            const std::int32_t t2r = add(a1r, a3r);
                            const std::int32_t t2i = add(a1i, a3i);
                            const std::int32_t t3r = sub(a1r, a3r);
                            const std::int32_t t3i = sub(a1i, a3i);

                            std::int32_t y1r = 0;
                            std::int32_t y1i = 0;
                            std::int32_t y3r = 0;
                            std::int32_t y3i = 0;
                            if constexpr (Inverse) {
                                y1r = add(t1r, t3i);
                                y1i = sub(t1i, t3r);
                                y3r = sub(t1r, t3i);
                                y3i = add(t1i, t3r);
                            }
                            else {
                                y1r = sub(t1r, t3i);
                                y1i = add(t1i, t3r);
                                y3r = add(t1r, t3i);
                                y3i = sub(t1i, t3r);
                            }
                            std::int32_t y2r = sub(t0r, t2r);
                            std::int32_t y2i = sub(t0i, t2i);

                            if (q != 0u) {
                                const std::size_t k1 = q * stride;
                                rotate<Inverse>(y1r, y1i, w.re(k1), w.im(k1));
                                rotate<Inverse>(y2r, y2i, w.re(2u * k1), w.im(2u * k1));
                                rotate<Inverse>(y3r, y3i, w.re(3u * k1), w.im(3u * k1));
                            }

                            *p0 = {add(t0r, t2r), add(t0i, t2i)};
                            *p2 = {y1r, y1i}; // the 4j + 1 sequence at q + L/2
                            *p1 = {y2r, y2i}; // the 4j + 2 sequence at q + L/4
                            *p3 = {y3r, y3i};
                        }
                    }
                }

                /// The radix-2 last stage (twiddle 1), inputs shifted by `shift` first.
                static void radix2_stage(cx* a, std::size_t m, int shift) noexcept {
                    for (std::size_t i = 0u; i < m; i += 2u) {
                        const std::int32_t a0r = shr_round(a[i].re, shift);
                        const std::int32_t a0i = shr_round(a[i].im, shift);
                        const std::int32_t a1r = shr_round(a[i + 1u].re, shift);
                        const std::int32_t a1i = shr_round(a[i + 1u].im, shift);
                        a[i]                   = {add(a0r, a1r), add(a0i, a1i)};
                        a[i + 1u]              = {sub(a0r, a1r), sub(a0i, a1i)};
                    }
                }

                /// The radix-4 DIF kernel of length m, a radix-2 last stage when log2 m is odd,
                /// output in bit-reversed order. Returns e; cum is the fixed policy's shift so far.
                template <bool Inverse, bool BlockFloating, typename Coefficients>
                static int kernel(const Coefficients& w, cx* a, std::size_t m, int e, int& cum) noexcept {
                    std::size_t span = m;
                    for (; span >= 4u; span /= 4u) {
                        cum += 2;
                        const int s = stage_shift<BlockFloating>(a, m, 2, e, cum);
                        e += s;
                        radix4_stage<Inverse>(w, a, m, span, m / span, s);
                    }
                    if (span == 2u) {
                        cum += 1;
                        const int s = stage_shift<BlockFloating>(a, m, 1, e, cum);
                        e += s;
                        radix2_stage(a, m, s);
                    }
                    return e;
                }

                // ---- the permutation (fft_srdif.h's, the same swaps) ----

                static constexpr unsigned trailing_ones(std::size_t v) noexcept {
                    unsigned c = 0u;
                    while ((v & 1u) != 0u) {
                        v >>= 1u;
                        ++c;
                    }
                    return c;
                }

                static void swap(cx* p, cx* q) noexcept {
                    const cx t = *p;
                    *p         = *q;
                    *q         = t;
                }

                /// The bit-reversal permutation of the m complex values, with no index table.
                static void permute(cx* a, std::size_t m) noexcept {
                    if (m < 16u) {
                        std::size_t j = 0u; // rev(i)
                        for (std::size_t i = 0u; i < m; ++i) {
                            if (i < j) {
                                swap(a + i, a + j);
                            }
                            j ^= m - (m >> (trailing_ones(i) + 1u));
                        }
                        return;
                    }
                    const std::size_t q = m / 4u;
                    cx*               p = a;
                    std::size_t       j = 0u;
                    for (std::size_t i = 0u; i < q; i += 4u, p += 4) {
                        cx* const s0 = a + j;
                        cx* const s1 = s0 + q;
                        cx* const s2 = s1 + q;
                        cx* const s3 = s2 + q;
                        cx* const p1 = p + q;
                        cx* const p2 = p1 + q;
                        swap(p + 1, s2);
                        swap(p1 + 1, s2 + 2);
                        swap(p + 2, s1);
                        swap(p + 3, s3);
                        swap(p1 + 3, s3 + 2);
                        swap(p2 + 3, s3 + 1);
                        if (i < j) {
                            swap(p, s0);
                            swap(p2 + 1, s2 + 1);
                            swap(p1 + 2, s1 + 2);
                            swap(p2 + q + 3, s3 + 3);
                        }
                        j ^= q - (q >> (trailing_ones(i >> 2u) + 1u));
                    }
                }

                // ---- the real post-pass and pre-pass ----

                /// DspTap's real_post_pass over the m entries, DC and Nyquist packed in entry 0 (its
                /// exp(+i) form), or, when Frame, the forward's output in D25's frame: conjugated,
                /// the Nyquist bin in entry m and both imaginary parts zero.
                template <bool Inverse, bool Frame, typename Coefficients>
                static void post_pass(const Coefficients& c, cx* a, std::size_t m) noexcept {
                    const std::int32_t r = a[0].re;
                    const std::int32_t i = a[0].im;
                    if constexpr (Inverse) {
                        a[0] = {shr_round(add(r, i), 1), shr_round(sub(r, i), 1)};
                    }
                    else if constexpr (Frame) {
                        a[0] = {add(r, i), 0};
                        a[m] = {sub(r, i), 0};
                    }
                    else {
                        a[0] = {add(r, i), sub(r, i)};
                    }
                    for (std::size_t k = 1u; k < m / 2u; ++k) {
                        cx* const    pk = a + k;     // u = a[k]
                        cx* const    pj = a + m - k; // v = conj a[m - k]
                        std::int32_t gr = sub(pk->re, pj->re);
                        std::int32_t gi = add(pk->im, pj->im);
                        rotate<Inverse>(gr, gi, c.re(k), c.im(k));
                        if constexpr (Frame && !Inverse) {
                            *pk = {sub(pk->re, gr), sub(gi, pk->im)}; // conj(u - G)
                            *pj = {add(pj->re, gr), sub(gi, pj->im)}; // conj(v' + conj G)
                        }
                        else {
                            *pk = {sub(pk->re, gr), sub(pk->im, gi)};
                            *pj = {add(pj->re, gr), sub(pj->im, gi)};
                        }
                    }
                    if constexpr (Frame && !Inverse) {
                        a[m / 2u].im = neg(a[m / 2u].im); // bin N/4, its own partner, only conjugated
                    }
                }

                // ---- the transforms ----

                /// The fixed-scaling forward over the m entries, in Q31 (pre-shift 1) or Q15's
                /// Q2.29 (0). When Frame, the output is D25's frame over m + 1 entries; otherwise
                /// DspTap's packed exp(+i) form. Returns the exponent, log2 n + pre_shift.
                template <bool Frame, typename Coefficients>
                static int forward(const Coefficients& w, const Coefficients& post, cx* a, std::size_t n,
                                   int pre_shift) noexcept {
                    const std::size_t m   = n / 2u;
                    int               cum = pre_shift; // folded into the first stage's shift
                    int               e   = kernel<false, false>(w, a, m, 0, cum);
                    permute(a, m);
                    cum += 1; // the real pass: one bit
                    e += shift_block(a, m, stage_shift<false>(a, m, 1, e, cum));
                    post_pass<false, Frame>(post, a, m);
                    return e;
                }

                /// The block-floating inverse of a Q31 frame of m + 1 entries into the n samples in
                /// entries 0 to m - 1, the unnormalized exp(+i) sum over the full spectrum being
                /// the result x 2^(returned e). DspTap's exponent is e - 1: its unnormalized
                /// inverse is half that sum.
                template <typename Coefficients>
                static int inverse(const Coefficients& w, const Coefficients& post, cx* a, std::size_t n) noexcept {
                    const std::size_t m = n / 2u;
                    // DspTap's exp(+i) input: the conjugated bins, the Nyquist bin in entry 0.
                    a[0].im = a[m].re;
                    for (std::size_t k = 1u; k < m; ++k) {
                        a[k].im = neg(a[k].im);
                    }
                    int e   = 0;
                    int cum = 2; // the fixed policy's pre-shift and the pre-pass's bit
                    e += shift_block(a, m, stage_shift<true>(a, m, 1, e, cum));
                    post_pass<true, false>(post, a, m);
                    e = kernel<true, true>(w, a, m, e, cum);
                    permute(a, m);
                    return e + 1;
                }
            };

            /// The coefficients of a Q31 table, from t: one int32 value each part.
            struct coefficients_q31 {
                const std::int32_t* t;
                std::int32_t        re(std::size_t k) const noexcept { return t[2u * k]; }
                std::int32_t        im(std::size_t k) const noexcept { return t[2u * k + 1u]; }
            };

            /// The int32 value of two int16 halves, low first: a Q15 table holds each Q1.30 value so.
            constexpr std::int32_t from_halves(std::int16_t lo, std::int16_t hi) noexcept {
                return static_cast<std::int32_t>(hi) * 65536
                       + static_cast<std::int32_t>(static_cast<std::uint16_t>(lo));
            }
            /// The low half of v as an int16 bit pattern, and the high half.
            constexpr std::int16_t low_half(std::int32_t v) noexcept {
                const auto u = static_cast<std::int32_t>(static_cast<std::uint32_t>(v) & 0xffffu);
                return narrow<std::int16_t>(u >= 32768 ? u - 65536 : u);
            }
            constexpr std::int16_t high_half(std::int32_t v) noexcept {
                return narrow<std::int16_t>(shift_right(v, 16));
            }

            /// A q31 table being built: one int32 value each.
            struct table_q31 {
                std::int32_t*          t;
                constexpr std::int32_t get(std::size_t i) const noexcept { return t[i]; }
                constexpr void         set(std::size_t i, std::int32_t v) const noexcept { t[i] = v; }
            };
            /// A q15 table being built: each value two int16 halves, low first.
            struct table_q15 {
                std::int16_t*          t;
                constexpr std::int32_t get(std::size_t i) const noexcept {
                    return from_halves(t[2u * i], t[2u * i + 1u]);
                }
                constexpr void set(std::size_t i, std::int32_t v) const noexcept {
                    t[2u * i]      = low_half(v);
                    t[2u * i + 1u] = high_half(v);
                }
            };

            /// The coefficients of a Q15 table, from t: each part two int16 halves.
            struct coefficients_q15 {
                const std::int16_t* t;
                std::int32_t        re(std::size_t k) const noexcept { return from_halves(t[4u * k], t[4u * k + 1u]); }
                std::int32_t im(std::size_t k) const noexcept { return from_halves(t[4u * k + 2u], t[4u * k + 3u]); }
            };

            /// Q2.29 to Q0.15: (y + 2^13) 2^-14, rounded half up and saturated.
            inline std::int16_t narrow_q15(std::int32_t y) noexcept {
                return clamp_sat<std::int16_t>(shift_right(static_cast<std::int64_t>(y) + 8192, 14));
            }
            /// -x in int16, saturated.
            inline std::int16_t negate_q15(std::int16_t x) noexcept {
                return clamp_sat<std::int16_t>(-static_cast<std::int64_t>(x));
            }

            /// The q15 forward over D25's frame of m + 1 entries, through the caller's scratch of
            /// m: widened to Q2.29, transformed, narrowed and unpacked conjugated.
            inline void fixed_forward_q15(const std::int16_t* tables, std::size_t n, complex<std::int16_t>* frame,
                                          complex<std::int32_t>* scratch) noexcept {
                const std::size_t      m  = n / 2u;
                const std::size_t      tw = fixed_fft::twiddle_count(n);
                const coefficients_q15 w{tables};
                const coefficients_q15 post{tables + 4u * tw};
                for (std::size_t k = 0u; k < m; ++k) { // two guard bits
                    scratch[k] = {shift_left(static_cast<std::int32_t>(frame[k].re), 14),
                                  shift_left(static_cast<std::int32_t>(frame[k].im), 14)};
                }
                static_cast<void>(fixed_fft::forward<false>(w, post, scratch, n, 0));
                frame[0] = {narrow_q15(scratch[0].re), 0};
                frame[m] = {narrow_q15(scratch[0].im), 0};
                for (std::size_t k = 1u; k < m; ++k) {
                    frame[k] = {narrow_q15(scratch[k].re), negate_q15(narrow_q15(scratch[k].im))};
                }
            }

            /// The q31 forward in place over D25's frame: fixed scaling, its pre-shift one bit.
            inline void fixed_forward_q31(const std::int32_t* tables, std::size_t n,
                                          complex<std::int32_t>* frame) noexcept {
                const std::size_t      tw = fixed_fft::twiddle_count(n);
                const coefficients_q31 w{tables};
                const coefficients_q31 post{tables + 2u * tw};
                static_cast<void>(fixed_fft::forward<true>(w, post, frame, n, 1));
            }

            /// The q31 block-floating inverse in place over D25's frame; returns e.
            inline int fixed_inverse_q31(const std::int32_t* tables, std::size_t n,
                                         complex<std::int32_t>* frame) noexcept {
                const std::size_t      tw = fixed_fft::twiddle_count(n);
                const coefficients_q31 w{tables};
                const coefficients_q31 post{tables + 2u * tw};
                return fixed_fft::inverse(w, post, frame, n);
            }

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_SRC_FFT_FIXED_H
