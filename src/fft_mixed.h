/// @file fft_mixed.h
/// @brief The floating engine at a length 2^k times 3, 5 or 15: a radix-f pass ahead of the split-radix kernel.
//
// Copyright 2026 Timothy Place
//
// A private header of the compiled core, instantiated for float and double in fft_mixed.cpp, a
// unit apart from the power-of-two transforms' (that file says why), over fft_srdif.h's kernel,
// permutation and real post-pass, which it runs unchanged.
//
// At N = 2M, M = f L (f = 3, 5 or 15, L a power of two from 4), the complex transform of the
// N/2 values z is Cooley and Tukey's index map: with n = L n1 + n2 and k = k1 + f k2 (n1, k1 < f;
// n2, k2 < L), W_M^(nk) = W_f^(n1 k1) W_M^(n2 k1) W_L^(n2 k2), so
//
//     Z[k1 + f k2] = sum over n2 of W_L^(n2 k2) [ W_M^(n2 k1) sum over n1 of z[L n1 + n2] W_f^(n1 k1) ].
//
// The forward, over the frame and in place:
//   1. the radix-f pass: for each n2 < L the f values a[L n1 + n2], their f-point transform, and
//      output k1 times W_M^(n2 k1), written back to a[L k1 + n2] (decimation in frequency);
//   2. on each block of L, the split-radix kernel and its permutation (fft_srdif.h), so block k1
//      holds Z[k1 + f k2] at k2;
//   3. the transpose a[k1 + f k2] = a[L k1 + k2], in place by following each of its cycles from
//      its leader, the least index in it, with one temporary;
//   4. the real post-pass (fft_srdif.h).
// The inverse is the pre-pass, then steps 1 to 3 in the other sense. Like the kernel, step 1 is
// the exp(+i) sum in the forward, the post-pass folding in the conjugation; it returns e = 1.
//
// The modules are written with their parentheses, since how a sum associates is its bits. Radix
// 3: m = x0 - (x1 + x2) / 2 and r = i sigma s3 (x1 - x2). Radix 5 in the form exact on a
// constant: with t1 = x1 + x4, t2 = x2 + x3, (c1 + c2) / 2 = -1/4 and K = (c1 - c2) / 2 =
// sqrt 5 / 4, m = x0 - (t1 + t2) / 4 and d = K (t1 - t2), so a constant leaves every bin but DC
// exactly zero, as at every power of two. Radix 15: Good and Thomas's map n = (5 n1 + 3 n2) mod 15
// on input and on output, so W_15^(nk) = W_3^(2 n1 k1) W_5^(3 n2 k2): five radix-3 modules, their
// outputs written rotated by 2, then three radix-5 modules, theirs rotated by 3, leave X[k] at k,
// the values never leaving the frame and at most five live.
//
// The twiddles W_M^(n2 k1) = W_N^(2 n2 k1) are read from the post table as the pass runs, the
// angle walked a quarter turn at a time, each its own loop, and a remainder r < N/4: cos = 2 Im
// C_r and sin = 2 Im C_(N/4 - r), then turned exactly by the quarter turn's rotation. These are
// the bits fft_srdif.h's unit() reads for the kernel's twiddles.
//
// The table at a mixed length, in T: post, the post-pass's C_k for k < N/4 (N/2 values) from the
// trigonometry at f (fft_trig.h); the module constants sin 2 pi/3, K, sin 2 pi/5 and sin 4 pi/5,
// each from the same trigonometry on the length's own grid and rounded once, zero where f has no
// such factor; the kernel's twiddles at L (fft_srdif.h's small and kernel parts, read out of this
// length's post table: the bits of the power of two 2L's); the count of the transpose's cycles,
// then a leader of each, exact integers (every index is below 2^19).
//
// Implemented from the published literature only:
//   J. W. Cooley and J. W. Tukey, "An algorithm for the machine calculation of complex Fourier
//     series," Math. Comp. 19(90), 297-301, 1965 (the index map).
//   W. M. Gentleman and G. Sande, "Fast Fourier transforms: for fun and profit," Proc. AFIPS Fall
//     Joint Computer Conference 29, 563-578, 1966 (the pass first, its outputs twiddled).
//   R. C. Singleton, "An algorithm for computing the mixed radix fast Fourier transform," IEEE
//     Trans. Audio Electroacoust. AU-17(2), 93-103, 1969 (the transforms for factors 3 and 5).
//   I. J. Good, "The interaction algorithm and practical Fourier analysis," J. R. Stat. Soc. B
//     20(2), 361-372, 1958; L. H. Thomas, "Using a computer to solve problems in physics," in
//     Applications of Digital Computers, Ginn, 1963 (the prime factor map of 15 = 3 x 5).
//   C. S. Burrus and P. W. Eschenbacher, "An in-place, in-order prime factor FFT algorithm," IEEE
//     Trans. ASSP 29(4), 806-817, 1981 (the map used on input and output).
//   P. F. Windley, "Transposing matrices in a digital computer," Computer Journal 2(1), 47-48,
//     1959 (the transpose by its cycles).

#ifndef CATENAE_SRC_FFT_MIXED_H
#define CATENAE_SRC_FFT_MIXED_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "catenae/compiler.h"
#include "catenae/fft.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "fft_srdif.h"
#include "fft_trig.h"

// The pass and the transpose are functions of their own, so the length-15 module's values and the
// kernel's list of pending blocks never share a frame. Under GCC the pass is kept scalar too: at
// -O2 and above GCC 13 vectorizes a loop of complex products for the Cortex-M55 into MVE's VCMUL
// and VCMLA, whose accumulation is fused though the core is built with contraction off, as it did
// the FFT FIR's product (src/fft_fir.cpp, Bench run 46021806011). Every function the pass calls
// carries the same attribute, so GCC may inline them into it.
#if defined(__GNUC__) && !defined(__clang__)
#define CATENAE_FFT_MIXED_SCALAR __attribute__((optimize("no-tree-vectorize")))
#else
#define CATENAE_FFT_MIXED_SCALAR
#endif

CATENAE_BEGIN_NAMESPACE


namespace detail {

    CATENAE_BEGIN_FFT_NAMESPACE

    /// The floating engine at a mixed length, over the spectrum's frame, for T = float or double.
    template <typename T>
    struct mixed {
        using cx     = complex<T>;
        using kernel = srdif<T>;

        /// A mixed length n = 2 f L.
        struct shape {
            std::size_t f;     ///< 3, 5 or 15
            std::size_t l;     ///< L, a power of two
            unsigned    log2l; ///< log2 L
        };

        static constexpr shape shape_of(std::size_t n) noexcept {
            const std::size_t f = fft_odd_part(n);
            const std::size_t l = n / 2u / f;
            return {f, l, static_cast<unsigned>(fft_log2(l))};
        }

        /// The module constants' place: after the post table.
        static constexpr std::size_t constants_at(std::size_t n) noexcept {
            return n / 2u;
        }

        /// The kernel's twiddles' place: after the four module constants.
        static constexpr std::size_t kernel_at(std::size_t n) noexcept {
            return n / 2u + 4u;
        }

        /// The cycles' count's place, the leaders following it.
        static constexpr std::size_t count_at(std::size_t n) noexcept {
            return kernel_at(n) + fft_kernel_table_size(shape_of(n).l);
        }

        /// A Q0.64 value of a non-negative value below 1.
        static constexpr std::uint64_t q64(fft_trig::wide_real v) noexcept {
            const int shift = -64 - v.e;
            return v.m == 0u || shift >= 64 ? 0u : v.m >> static_cast<unsigned>(shift);
        }

        /// The table at a mixed length n, each first-octant angle b of n's grid read from
        /// angle(b). Constexpr: the same statements make a constant and a table in a caller's
        /// storage, and find the cycles' leaders with no storage of their own.
        template <typename Angles>
        static constexpr void fill_from(T* t, std::size_t n, const Angles& angle) noexcept {
            const shape s = shape_of(n);
            kernel::fill_post_from(t, n, angle);
            // sin 2 pi/3 = cos 30 degrees (n/12); sin 2 pi/5 = cos 18 (n/20); sin 4 pi/5 =
            // sin 36 (n/10); K = (cos 36 + sin 18) / 2, the two mantissas added before rounding.
            T* const k = t + constants_at(n);
            k[0]       = s.f % 3u == 0u ? fft_trig::to_sample<T>(angle(n / 12u).cos) : T(0);
            k[1]       = T(0);
            k[2]       = T(0);
            k[3]       = T(0);
            if (s.f % 5u == 0u) {
                const fft_trig::octant_values v36 = angle(n / 10u);
                const fft_trig::octant_values v18 = angle(n / 20u);
                const std::uint64_t           c36 = q64(v36.cos);
                const std::uint64_t           s18 = q64(v18.sin);
                k[1] = fft_trig::to_sample<T>(fft_trig::normalized((c36 >> 1u) + (s18 >> 1u) + (c36 & s18 & 1u), -64));
                k[2] = fft_trig::to_sample<T>(v18.cos);
                k[3] = fft_trig::to_sample<T>(v36.sin);
            }
            // The kernel's twiddles at L, as fill_tables writes those of the power of two 2L.
            T* const small_tables = t + kernel_at(n);
            if (s.l >= 32u) {
                kernel::fill_kernel(small_tables, 32u, t, n);
            }
            if (s.l >= 64u) {
                kernel::fill_kernel(small_tables + 12, 64u, t, n);
            }
            if (s.l >= 128u) {
                kernel::fill_kernel(small_tables + 48, s.l, t, n);
            }
            T* const    count   = t + count_at(n);
            std::size_t leaders = 0u;
            for (std::size_t i = 1u; i + 1u < n / 2u; ++i) {
                if (fft_leads(i, s.f, s.log2l)) {
                    count[1u + leaders] = static_cast<T>(i);
                    ++leaders;
                }
            }
            count[0] = static_cast<T>(leaders);
        }

        /// The table at a mixed length n, its angles computed as they are read: for from_spec().
        static constexpr void fill_tables(T* t, std::size_t n) noexcept {
            const std::size_t f = fft_odd_part(n);
            fill_from(t, n, fft_trig::octant_source{fft_log2(n / f), static_cast<std::uint32_t>(f)});
        }

        /// The forward transform of the n real samples held as a[0 .. n/2) into the n/2 + 1
        /// bins a[0 .. n/2].
        static void forward(const T* tables, std::size_t n, cx* a) noexcept {
            pass<false>(tables, n, a);
            blocks<false>(tables, n, a);
            transpose(tables, n, a);
            kernel::template post_pass<false>(tables, n, a);
        }

        /// The inverse: the bins a[0 .. n/2] into (n/2) x the samples, as a[0 .. n/2).
        static void inverse(const T* tables, std::size_t n, cx* a) noexcept {
            kernel::template post_pass<true>(tables, n, a);
            pass<true>(tables, n, a);
            blocks<true>(tables, n, a);
            transpose(tables, n, a);
        }

        // ---- the radix-f pass ----

        /// The module constants, read once a pass.
        struct constants {
            T s3; ///< sin 2 pi/3
            T k;  ///< sqrt 5 / 4
            T s1; ///< sin 2 pi/5
            T s2; ///< sin 4 pi/5
        };

        /// i s a in the sense sigma: +1 is exp(+i).
        template <int Sigma>
        CATENAE_FFT_MIXED_SCALAR static cx turned(T s, cx a) noexcept {
            if constexpr (Sigma > 0) {
                return {-(s * a.im), s * a.re};
            }
            else {
                return {s * a.im, -(s * a.re)};
            }
        }

        /// The 3-point transform in the sense sigma, in place.
        template <int Sigma>
        CATENAE_FFT_MIXED_SCALAR static void dft3(cx& x0, cx& x1, cx& x2, const constants& c) noexcept {
            const cx t1{x1.re + x2.re, x1.im + x2.im};
            const cx t2{x1.re - x2.re, x1.im - x2.im};
            const cx m{x0.re - T(0.5) * t1.re, x0.im - T(0.5) * t1.im};
            const cx r = turned<Sigma>(c.s3, t2);
            x0         = {x0.re + t1.re, x0.im + t1.im};
            x1         = {m.re + r.re, m.im + r.im};
            x2         = {m.re - r.re, m.im - r.im};
        }

        /// The 5-point transform in the sense sigma, in place, in the form exact on a constant.
        template <int Sigma>
        CATENAE_FFT_MIXED_SCALAR static void dft5(cx& x0, cx& x1, cx& x2, cx& x3, cx& x4, const constants& c) noexcept {
            const cx t1{x1.re + x4.re, x1.im + x4.im};
            const cx t2{x2.re + x3.re, x2.im + x3.im};
            const cx t3{x1.re - x4.re, x1.im - x4.im};
            const cx t4{x2.re - x3.re, x2.im - x3.im};
            const cx u{t1.re + t2.re, t1.im + t2.im};
            const cx m{x0.re - T(0.25) * u.re, x0.im - T(0.25) * u.im};
            const cx d{c.k * (t1.re - t2.re), c.k * (t1.im - t2.im)};
            const cx a1{m.re + d.re, m.im + d.im};
            const cx a2{m.re - d.re, m.im - d.im};
            const cx b1 = turned<Sigma>(T(1), {c.s1 * t3.re + c.s2 * t4.re, c.s1 * t3.im + c.s2 * t4.im});
            const cx b2 = turned<Sigma>(T(1), {c.s2 * t3.re - c.s1 * t4.re, c.s2 * t3.im - c.s1 * t4.im});
            x0          = {x0.re + u.re, x0.im + u.im};
            x1          = {a1.re + b1.re, a1.im + b1.im};
            x4          = {a1.re - b1.re, a1.im - b1.im};
            x2          = {a2.re + b2.re, a2.im + b2.im};
            x3          = {a2.re - b2.re, a2.im - b2.im};
        }

        /// Good and Thomas's map of 15: the five radix-3 modules take positions g[j], g[5 + j],
        /// g[10 + j] and the three radix-5 modules g[5 k1 .. 5 k1 + 4], g[i] = (5 (i / 5) + 3 (i
        /// mod 5)) mod 15.
        static constexpr std::size_t k_good_thomas[15] = {0u,  3u, 6u,  9u,  12u, 5u, 8u, 11u,
                                                          14u, 2u, 10u, 13u, 1u,  4u, 7u};

        /// The f-point transform of a[0], a[st], ... a[(f - 1) st], in place and in order.
        template <int Sigma>
        CATENAE_FFT_MIXED_SCALAR static void column(cx* a, std::size_t st, std::size_t f, const constants& c) noexcept {
            if (f == 3u) {
                cx x0 = a[0];
                cx x1 = a[st];
                cx x2 = a[2u * st];
                dft3<Sigma>(x0, x1, x2, c);
                a[0]       = x0;
                a[st]      = x1;
                a[2u * st] = x2;
                return;
            }
            if (f == 5u) {
                cx x0 = a[0];
                cx x1 = a[st];
                cx x2 = a[2u * st];
                cx x3 = a[3u * st];
                cx x4 = a[4u * st];
                dft5<Sigma>(x0, x1, x2, x3, x4, c);
                a[0]       = x0;
                a[st]      = x1;
                a[2u * st] = x2;
                a[3u * st] = x3;
                a[4u * st] = x4;
                return;
            }
            for (std::size_t j = 0u; j < 5u; ++j) {
                cx* const p0 = a + st * k_good_thomas[j];
                cx* const p1 = a + st * k_good_thomas[5u + j];
                cx* const p2 = a + st * k_good_thomas[10u + j];
                cx        x0 = *p0;
                cx        x1 = *p1;
                cx        x2 = *p2;
                dft3<Sigma>(x0, x1, x2, c);
                *p0 = x0; // rotated by 2: position k holds output 2k mod 3
                *p1 = x2;
                *p2 = x1;
            }
            for (std::size_t k1 = 0u; k1 < 3u; ++k1) {
                const std::size_t* const g  = k_good_thomas + 5u * k1;
                cx* const                q0 = a + st * g[0];
                cx* const                q1 = a + st * g[1];
                cx* const                q2 = a + st * g[2];
                cx* const                q3 = a + st * g[3];
                cx* const                q4 = a + st * g[4];
                cx                       x0 = *q0;
                cx                       x1 = *q1;
                cx                       x2 = *q2;
                cx                       x3 = *q3;
                cx                       x4 = *q4;
                dft5<Sigma>(x0, x1, x2, x3, x4, c);
                *q0 = x0; // rotated by 3: position k holds output 3k mod 5
                *q1 = x3;
                *q2 = x1;
                *q3 = x4;
                *q4 = x2;
            }
        }

        /// x times the twiddle whose cosine and sine at r, Q quarter turns on, are cr and sr: times
        /// i per quarter turn, (c, s), (-s, c), (-c, -s), (s, -c), and conjugated in the inverse.
        template <bool Inverse, unsigned Q>
        CATENAE_FFT_MIXED_SCALAR static void times(cx& x, T cr, T sr) noexcept {
            T c  = cr;
            T sn = sr;
            if constexpr (Q == 1u) {
                c  = -sr;
                sn = cr;
            }
            else if constexpr (Q == 2u) {
                c  = -cr;
                sn = -sr;
            }
            else if constexpr (Q == 3u) {
                c  = sr;
                sn = -cr;
            }
            const T  wi = Inverse ? -sn : sn;
            const cx v  = x;
            x           = {v.re * c - v.im * wi, v.re * wi + v.im * c};
        }

        /// The outputs from k1 on whose angles lie in quarter turn Q, r of n's grid past its start
        /// and rising by step: the cosine at r is 2 im_r, the sine 2 im_(n/4 - r), and 0 at r = 0,
        /// where only the quarter turn's first output can lie. Returns the first output past the
        /// quarter turn, r then counted from the next one.
        template <bool Inverse, unsigned Q>
        CATENAE_FFT_MIXED_SCALAR static std::size_t
        quadrant(cx* CATENAE_RESTRICT a, std::size_t st, std::size_t f, std::size_t k1, std::size_t& r,
                 std::size_t step, const T* CATENAE_RESTRICT post, std::size_t quarter) noexcept {
            if (k1 < f && r == 0u) {
                times<Inverse, Q>(a[k1 * st], T(2) * post[1u], T(0));
                ++k1;
                r += step;
            }
            while (k1 < f && r < quarter) {
                times<Inverse, Q>(a[k1 * st], T(2) * post[2u * r + 1u], T(2) * post[2u * (quarter - r) + 1u]);
                ++k1;
                r += step;
            }
            if (k1 < f) {
                r -= quarter;
            }
            return k1;
        }

        /// Outputs k1 = 1 to f - 1 at a[k1 st] times W_M^(n2 k1), conjugated in the inverse.
        ///
        /// The angle 2 n2 k1 of n's grid rises with k1 and stays below a turn (2 n2 k1 < 2 L f =
        /// n), so the outputs are taken a quarter turn at a time, each its own loop with its
        /// rotation fixed; at n2 = 0 every angle is 0.
        template <bool Inverse>
        CATENAE_FFT_MIXED_SCALAR static void twiddle(cx* CATENAE_RESTRICT a, std::size_t st, std::size_t f,
                                                     std::size_t n2, const T* CATENAE_RESTRICT post,
                                                     std::size_t n) noexcept {
            if (n2 == 0u) {
                const T one = T(2) * post[1u];
                for (std::size_t k1 = 1u; k1 < f; ++k1) {
                    times<Inverse, 0u>(a[k1 * st], one, T(0));
                }
                return;
            }
            const std::size_t quarter = n / 4u;
            const std::size_t step    = 2u * n2;
            std::size_t       r       = step;
            std::size_t       k1      = quadrant<Inverse, 0u>(a, st, f, 1u, r, step, post, quarter);
            k1                        = quadrant<Inverse, 1u>(a, st, f, k1, r, step, post, quarter);
            k1                        = quadrant<Inverse, 2u>(a, st, f, k1, r, step, post, quarter);
            static_cast<void>(quadrant<Inverse, 3u>(a, st, f, k1, r, step, post, quarter));
        }

        /// The radix-f pass, in place: column n2 is a[n2], a[L + n2], ... a[(f - 1) L + n2].
        template <bool Inverse>
        CATENAE_NOINLINE CATENAE_FFT_MIXED_SCALAR static void pass(const T* tables, std::size_t n, cx* a) noexcept {
            constexpr int   sigma = Inverse ? -1 : 1; // the kernel is the exp(+i) sum in the forward
            const shape     s     = shape_of(n);
            const T* const  k     = tables + constants_at(n);
            const constants c{k[0], k[1], k[2], k[3]};
            for (std::size_t n2 = 0u; n2 < s.l; ++n2) {
                column<sigma>(a + n2, s.l, s.f, c);
                twiddle<Inverse>(a + n2, s.l, s.f, n2, tables, n);
            }
        }

        // ---- the blocks and the transpose ----

        /// The kernel and its permutation on each block of L, over the kernel's twiddles as a
        /// length 2L's table holds them (the kernel reads its own from 2L / 2 values in).
        template <bool Inverse>
        static void blocks(const T* tables, std::size_t n, cx* a) noexcept {
            const shape    s   = shape_of(n);
            const T* const sub = tables + kernel_at(n) - s.l;
            for (std::size_t k1 = 0u; k1 < s.f; ++k1) {
                kernel::template kernel<Inverse>(sub, 2u * s.l, a + s.l * k1, s.l);
                kernel::permute(2u * s.l, a + s.l * k1);
            }
        }

        /// The transpose in place: each cycle followed from its leader with one temporary. The
        /// next index, fft_transposed's, is taken as f j - (M - 1) (j / L): the two products
        /// are independent, so a step of the cycle waits on one of them, not on a mask, a
        /// product and a sum.
        CATENAE_NOINLINE static void transpose(const T* tables, std::size_t n, cx* a) noexcept {
            const shape       s       = shape_of(n);
            const std::size_t m1      = (s.f << s.log2l) - 1u;
            const T* const    count   = tables + count_at(n);
            const auto        cycles  = static_cast<std::size_t>(count[0]);
            const T* const    leaders = count + 1;
            for (std::size_t c = 0u; c < cycles; ++c) {
                const auto  first = static_cast<std::size_t>(leaders[c]);
                cx          held  = a[first];
                std::size_t j     = s.f * first - m1 * (first >> s.log2l);
                // Two steps a turn, the value in hand alternating between held and moved.
                while (j != first) {
                    const cx moved = a[j];
                    a[j]           = held;
                    j              = s.f * j - m1 * (j >> s.log2l);
                    if (j == first) {
                        held = moved;
                        break;
                    }
                    held = a[j];
                    a[j] = moved;
                    j    = s.f * j - m1 * (j >> s.log2l);
                }
                a[first] = held;
            }
        }
    };

    CATENAE_END_FFT_NAMESPACE

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_SRC_FFT_MIXED_H
