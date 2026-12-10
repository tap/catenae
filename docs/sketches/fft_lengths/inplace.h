// The revised design's transform, as a sketch (docs/design/fft_lengths.md, sections 4 and 5, as
// revised after the audit of 2026-12-07): at N = 2M, M = f L (f = 3, 5 or 15, L a power of two),
// the radix-f pass in place in the frame with its twiddles from the post table, the library's own
// split-radix kernel (src/fft_srdif.h) on each of the f blocks of L, the blocks' transpose in place
// by the cycle leaders the table holds, and the library's own real post-pass. No scratch.
//
// The length-15 module is Burrus and Eschenbacher's in-place, in-order prime factor form: Good and
// Thomas's map n = (5 n1 + 3 n2) mod 15 on input and on output, so a radix-3 module's outputs are
// written rotated by 2 and a radix-5 module's by 3, and the 15 values never leave the frame.
// The radix-5 module is the form exact on a constant (choice G): with (c1 + c2) / 2 = -1/4 and
// K = (c1 - c2) / 2 = sqrt 5 / 4, x0 - (t1 + t2) / 4 +- K (t1 - t2). Singleton = true keeps
// Singleton's x0 + c1 t1 + c2 t2 for the comparison.
//
// forward_scratch() is the audited design's order beside it (the pass from the frame into a
// scratch, the kernel on the scratch, the gather back), over the same modules and table, so the
// two differ by the gather alone.
//
// Copyright 2026 Timothy Place
//
// Throwaway evidence, as docs/sketches/config-state/ is: nothing in the library is built from it.

#ifndef CATENAE_SKETCH_FFT_LENGTHS_INPLACE_H
#define CATENAE_SKETCH_FFT_LENGTHS_INPLACE_H

#include <cstddef>
#include <cstdint>

#include "tables_any.h"

namespace sketch {

// ---- the cycles of the transpose ---------------------------------------------------------------

/// The transpose a[k1 + f k2] = a[L k1 + k2] moves the value at i = L k1 + k2 to k1 + f k2, which
/// is f i mod (M - 1) for 0 < i < M - 1; 0 and M - 1 stay. L is a power of two, so no division.
constexpr std::size_t moved_to(std::size_t i, std::size_t f, unsigned log2l) noexcept {
    return (i >> log2l) + f * (i & ((std::size_t{1} << log2l) - 1u));
}

/// log2 of L at a length n of the set.
constexpr unsigned log2_l(std::size_t n) noexcept {
    return static_cast<unsigned>(split(n).l) - 1u;
}

/// Whether i leads its cycle: the least index of a cycle longer than one. Each step taken is
/// counted into steps, so the cost of finding the leaders can be stated.
constexpr bool leads(std::size_t i, std::size_t f, unsigned log2l, std::size_t& steps) noexcept {
    std::size_t j = moved_to(i, f, log2l);
    if (j == i) {
        return false;
    }
    while (j != i) {
        ++steps;
        if (j < i) {
            return false;
        }
        j = moved_to(j, f, log2l);
    }
    return true;
}

/// The count of cycle leaders at a length n of the set: 0 at a power of two.
constexpr std::size_t cycle_count(std::size_t n) noexcept {
    const split_length sl = split(n);
    const std::size_t  m  = n / 2u;
    if (sl.f == 1u) {
        return 0u;
    }
    std::size_t count = 0u;
    std::size_t steps = 0u;
    for (std::size_t i = 1u; i + 1u < m; ++i) {
        count += leads(i, sl.f, log2_l(n), steps) ? 1u : 0u;
    }
    return count;
}

// ---- the table ------------------------------------------------------------------------------

/// The module constants: sin 2pi/3, K = sqrt 5 / 4, sin 2pi/5, sin 4pi/5; Singleton's form
/// holds cos 2pi/5 and cos 4pi/5 too.
constexpr std::size_t module_constants(bool singleton) noexcept {
    return singleton ? 6u : 4u;
}

/// The values of T at a mixed length n: the post-pass's N/2, the module constants, the split-radix
/// kernel's twiddles at L, the count of the transpose's cycle leaders and the leaders, each an
/// exact integer in T.
constexpr std::size_t inplace_table_size(std::size_t n, bool singleton = false) noexcept {
    const split_length sl = split(n);
    const std::size_t  l  = (n / 2u) / sl.f;
    return n / 2u + module_constants(singleton) + (srdif<float>::table_size(2u * l) - l) + 1u + cycle_count(n);
}

/// The offset of the leaders' count in the table, a formula of n; the leaders follow it.
constexpr std::size_t leaders_offset(std::size_t n, bool singleton = false) noexcept {
    const split_length sl = split(n);
    const std::size_t  l  = (n / 2u) / sl.f;
    return n / 2u + module_constants(singleton) + (srdif<float>::table_size(2u * l) - l);
}

/// A Q0.64 value of a wide real below 1.
constexpr std::uint64_t q64(ft::wide_real v) noexcept {
    const int shift = -64 - v.e;
    return shift >= 64 ? 0u : v.m >> static_cast<unsigned>(shift);
}

/// The module constants at n, each from the trigonometry on n's own grid and rounded once:
/// sin 2pi/3 = cos 30 degrees (n/12), sin 2pi/5 = cos 18 (n/20), sin 4pi/5 = sin 36 (n/10), and
/// K = (cos 36 + sin 18) / 2, the two 64-bit mantissas added in integers before the rounding.
template <typename T>
constexpr void fill_constants(T* k, std::size_t n, bool singleton) noexcept {
    const split_length sl = split(n);
    k[0]                  = T(0);
    k[1]                  = T(0);
    k[2]                  = T(0);
    k[3]                  = T(0);
    if (sl.f % 3u == 0u) {
        k[0] = ft::to_sample<T>(first_octant(n / 12u, sl.l, sl.f).cos);
    }
    if (sl.f % 5u == 0u) {
        const ft::octant_values v36 = first_octant(n / 10u, sl.l, sl.f);
        const ft::octant_values v18 = first_octant(n / 20u, sl.l, sl.f);
        const std::uint64_t     c36 = q64(v36.cos);
        const std::uint64_t     s18 = q64(v18.sin);
        const std::uint64_t     kq  = (c36 >> 1u) + (s18 >> 1u) + (c36 & s18 & 1u);
        k[1]                        = ft::to_sample<T>(ft::normalized(kq, -64));
        k[2]                        = ft::to_sample<T>(v18.cos);
        k[3]                        = ft::to_sample<T>(v36.sin);
        if (singleton) {
            k[4] = ft::to_sample<T>(v18.sin);  // cos 2pi/5 = sin 18
            k[5] = -ft::to_sample<T>(v36.cos); // cos 4pi/5 = -cos 36
        }
    }
}

/// The table at a mixed length n: constexpr, so the same statements make a constant and a table
/// in a caller's storage. The leaders are found with no storage of their own, as make() can.
template <typename T>
constexpr void fill_inplace(T* t, std::size_t n, bool singleton = false) noexcept {
    const split_length sl = split(n);
    const std::size_t  m  = n / 2u;
    const std::size_t  l  = m / sl.f;
    fill_post_any(t, n);
    T* const k = t + n / 2u;
    fill_constants(k, n, singleton);
    T* const small_tables = k + module_constants(singleton);
    if (l >= 32u) {
        srdif<T>::fill_kernel(small_tables, 32u, t, n);
    }
    if (l >= 64u) {
        srdif<T>::fill_kernel(small_tables + 12, 64u, t, n);
    }
    if (l >= 128u) {
        srdif<T>::fill_kernel(small_tables + 48, l, t, n);
    }
    T* const    count   = t + leaders_offset(n, singleton);
    T*          leaders = count + 1;
    std::size_t steps   = 0u;
    std::size_t c       = 0u;
    for (std::size_t i = 1u; i + 1u < m; ++i) {
        if (leads(i, sl.f, log2_l(n), steps)) {
            leaders[c++] = static_cast<T>(i);
        }
    }
    *count = static_cast<T>(c);
}

// ---- the transform -------------------------------------------------------------------------

template <typename T, bool Singleton = false>
struct inplace_engine {
    using cx = catenae::complex<T>;

    struct constants {
        T s3;
        T k;
        T s1;
        T s2;
        T c1;
        T c2;
    };

    static constants read_constants(const T* t, std::size_t n) noexcept {
        const T* k = t + n / 2u;
        return {k[0], k[1], k[2], k[3], Singleton ? k[4] : T(0), Singleton ? k[5] : T(0)};
    }

    /// i a, in the sense sigma.
    template <int Sigma>
    static cx turn(T s, cx a) noexcept {
        return Sigma > 0 ? cx{-s * a.im, s * a.re} : cx{s * a.im, -s * a.re};
    }

    /// The 3-point DFT in the sense sigma (+1: exp(+i)), in place.
    template <int Sigma>
    static void dft3(cx& x0, cx& x1, cx& x2, const constants& c) noexcept {
        const cx t1{x1.re + x2.re, x1.im + x2.im};
        const cx t2{x1.re - x2.re, x1.im - x2.im};
        const cx mm{x0.re - T(0.5) * t1.re, x0.im - T(0.5) * t1.im};
        const cx r = turn<Sigma>(c.s3, t2);
        x0         = cx{x0.re + t1.re, x0.im + t1.im};
        x1         = cx{mm.re + r.re, mm.im + r.im};
        x2         = cx{mm.re - r.re, mm.im - r.im};
    }

    /// The 5-point DFT in the sense sigma, in place: the form exact on a constant, or Singleton's.
    template <int Sigma>
    static void dft5(cx& x0, cx& x1, cx& x2, cx& x3, cx& x4, const constants& c) noexcept {
        const cx t1{x1.re + x4.re, x1.im + x4.im};
        const cx t2{x2.re + x3.re, x2.im + x3.im};
        const cx t3{x1.re - x4.re, x1.im - x4.im};
        const cx t4{x2.re - x3.re, x2.im - x3.im};
        const cx sum{t1.re + t2.re, t1.im + t2.im};
        cx       a1{};
        cx       a2{};
        if (Singleton) { // (x0 + c1 t1) + c2 t2, its parentheses written
            a1 = cx{(x0.re + c.c1 * t1.re) + c.c2 * t2.re, (x0.im + c.c1 * t1.im) + c.c2 * t2.im};
            a2 = cx{(x0.re + c.c2 * t1.re) + c.c1 * t2.re, (x0.im + c.c2 * t1.im) + c.c1 * t2.im};
        }
        else { // x0 - (t1 + t2) / 4 +- K (t1 - t2): a constant gives 0 exactly
            const cx mm{x0.re - T(0.25) * sum.re, x0.im - T(0.25) * sum.im};
            const cx d{c.k * (t1.re - t2.re), c.k * (t1.im - t2.im)};
            a1 = cx{mm.re + d.re, mm.im + d.im};
            a2 = cx{mm.re - d.re, mm.im - d.im};
        }
        const cx b1 = turn<Sigma>(T(1), cx{c.s1 * t3.re + c.s2 * t4.re, c.s1 * t3.im + c.s2 * t4.im});
        const cx b2 = turn<Sigma>(T(1), cx{c.s2 * t3.re - c.s1 * t4.re, c.s2 * t3.im - c.s1 * t4.im});
        x0          = cx{x0.re + sum.re, x0.im + sum.im};
        x1          = cx{a1.re + b1.re, a1.im + b1.im};
        x4          = cx{a1.re - b1.re, a1.im - b1.im};
        x2          = cx{a2.re + b2.re, a2.im + b2.im};
        x3          = cx{a2.re - b2.re, a2.im - b2.im};
    }

    /// The f-point DFT of src[0], src[st], ... src[(f - 1) st] into dst at the same places, in
    /// order; in place when dst is src. At 15, Good and Thomas's map on input and output: five
    /// radix-3 modules, outputs rotated by 2, then three radix-5 modules over dst, outputs rotated
    /// by 3 (Burrus and Eschenbacher). At most five values live.
    template <int Sigma>
    static void column(const cx* src, cx* dst, std::size_t st, std::size_t f, const constants& c) noexcept {
        if (f == 3u) {
            cx x0 = src[0], x1 = src[st], x2 = src[2u * st];
            dft3<Sigma>(x0, x1, x2, c);
            dst[0]       = x0;
            dst[st]      = x1;
            dst[2u * st] = x2;
            return;
        }
        if (f == 5u) {
            cx x0 = src[0], x1 = src[st], x2 = src[2u * st], x3 = src[3u * st], x4 = src[4u * st];
            dft5<Sigma>(x0, x1, x2, x3, x4, c);
            dst[0]       = x0;
            dst[st]      = x1;
            dst[2u * st] = x2;
            dst[3u * st] = x3;
            dst[4u * st] = x4;
            return;
        }
        for (std::size_t n2 = 0u; n2 < 5u; ++n2) {
            const std::size_t p0 = st * ((3u * n2) % 15u);
            const std::size_t p1 = st * ((5u + 3u * n2) % 15u);
            const std::size_t p2 = st * ((10u + 3u * n2) % 15u);
            cx                x0 = src[p0], x1 = src[p1], x2 = src[p2];
            dft3<Sigma>(x0, x1, x2, c);
            dst[p0] = x0; // rotated by 2: position k holds output 2k mod 3
            dst[p1] = x2;
            dst[p2] = x1;
        }
        for (std::size_t k1 = 0u; k1 < 3u; ++k1) {
            cx* const q0 = dst + st * ((5u * k1) % 15u);
            cx* const q1 = dst + st * ((5u * k1 + 3u) % 15u);
            cx* const q2 = dst + st * ((5u * k1 + 6u) % 15u);
            cx* const q3 = dst + st * ((5u * k1 + 9u) % 15u);
            cx* const q4 = dst + st * ((5u * k1 + 12u) % 15u);
            cx        x0 = *q0, x1 = *q1, x2 = *q2, x3 = *q3, x4 = *q4;
            dft5<Sigma>(x0, x1, x2, x3, x4, c);
            *q0 = x0; // rotated by 3: position k holds output 3k mod 5
            *q1 = x3;
            *q2 = x1;
            *q3 = x4;
            *q4 = x2;
        }
    }

    /// x times W_M^(n2 k1) for k1 = 1 .. f - 1 at v[k1 st], the angle walked on the N grid by
    /// quarter turns and read from the post table (cos = 2 im_r, sin = 2 im_(N/4 - r)).
    template <bool Inverse>
    static void twiddle(cx* v, std::size_t st, std::size_t f, std::size_t n2, const T* post, std::size_t n) noexcept {
        const std::size_t quarter = n / 4u;
        std::size_t       q = 0u, r = 0u;
        for (std::size_t k1 = 1u; k1 < f; ++k1) {
            r += 2u * n2;
            while (r >= quarter) {
                r -= quarter;
                ++q;
            }
            T c  = T(2) * post[2u * r + 1u];
            T sn = r == 0u ? T(0) : T(2) * post[2u * (quarter - r) + 1u];
            switch (q & 3u) {
            case 1u: {
                const T t0 = c;
                c          = -sn;
                sn         = t0;
                break;
            }
            case 2u:
                c  = -c;
                sn = -sn;
                break;
            case 3u: {
                const T t0 = c;
                c          = sn;
                sn         = -t0;
                break;
            }
            default:
                break;
            }
            const T  wi = Inverse ? -sn : sn;
            const cx x  = v[k1 * st];
            v[k1 * st]  = cx{x.re * c - x.im * wi, x.re * wi + x.im * c};
        }
    }

    /// The radix-f pass, in place: column n2 is a[n2], a[L + n2], ... a[(f - 1) L + n2].
    template <bool Inverse>
    __attribute__((noinline)) static void pass(const T* t, std::size_t n, cx* a) noexcept {
        constexpr int      sigma = Inverse ? -1 : +1; // the split-radix kernel is exp(+i) forward
        const split_length sl    = split(n);
        const std::size_t  l     = (n / 2u) / sl.f;
        const constants    c     = read_constants(t, n);
        for (std::size_t n2 = 0u; n2 < l; ++n2) {
            column<sigma>(a + n2, a + n2, l, sl.f, c);
            twiddle<Inverse>(a + n2, l, sl.f, n2, t, n);
        }
    }

    /// The kernel and its permutation on each block of L.
    template <bool Inverse>
    static void blocks(const T* t, std::size_t n, cx* a) noexcept {
        const split_length sl  = split(n);
        const std::size_t  l   = (n / 2u) / sl.f;
        const T*           sub = t + n / 2u + module_constants(Singleton) - l;
        for (std::size_t k1 = 0u; k1 < sl.f; ++k1) {
            srdif<T>::template kernel<Inverse>(sub, 2u * l, a + l * k1, l);
            srdif<T>::permute(2u * l, a + l * k1);
        }
    }

    /// The transpose in place: one temporary, each cycle followed from its leader.
    __attribute__((noinline)) static void transpose(const T* t, std::size_t n, cx* a) noexcept {
        const split_length sl      = split(n);
        const unsigned     lg      = log2_l(n);
        const T*           leaders = t + leaders_offset(n, Singleton) + 1;
        const auto         count   = static_cast<std::size_t>(leaders[-1]);
        for (std::size_t c = 0u; c < count; ++c) {
            const auto  s = static_cast<std::size_t>(leaders[c]);
            cx          v = a[s];
            std::size_t j = moved_to(s, sl.f, lg);
            while (j != s) {
                const cx w = a[j];
                a[j]       = v;
                v          = w;
                j          = moved_to(j, sl.f, lg);
            }
            a[s] = v;
        }
    }

    template <bool Inverse>
    static void complex_transform(const T* t, std::size_t n, cx* a) noexcept {
        pass<Inverse>(t, n, a);
        blocks<Inverse>(t, n, a);
        transpose(t, n, a);
    }

    static void forward(const T* t, std::size_t n, cx* a) noexcept {
        complex_transform<false>(t, n, a);
        srdif<T>::template post_pass<false>(t, n, a);
    }

    /// @return 1: the frame times 2 is N x, as the power-of-two engine's.
    static int inverse(const T* t, std::size_t n, cx* a) noexcept {
        srdif<T>::template post_pass<true>(t, n, a);
        complex_transform<true>(t, n, a);
        return 1;
    }

    /// The audited order: the pass from a into s, the kernel on s, the gather s into a.
    static void forward_scratch(const T* t, std::size_t n, cx* a, cx* s) noexcept {
        const split_length sl = split(n);
        const std::size_t  l  = (n / 2u) / sl.f;
        const constants    c  = read_constants(t, n);
        for (std::size_t n2 = 0u; n2 < l; ++n2) {
            column<+1>(a + n2, s + n2, l, sl.f, c);
            twiddle<false>(s + n2, l, sl.f, n2, t, n);
        }
        blocks<false>(t, n, s);
        for (std::size_t k1 = 0u; k1 < sl.f; ++k1) {
            for (std::size_t k2 = 0u; k2 < l; ++k2) {
                a[k1 + sl.f * k2] = s[l * k1 + k2];
            }
        }
        srdif<T>::template post_pass<false>(t, n, a);
    }
};

} // namespace sketch

#endif
