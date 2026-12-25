// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/structures): the arithmetic the structures have beside
// the second sketch's terms: the two ramps of a faded input, the join of two hops' spectra, and the
// short complex transform along the hops of many bins at once. Compiled at contraction off and
// scalar under GCC, as partitioned_fir_kernel.cpp is and for its reasons, so the output's bits are
// a function of the input and the designs alone.
//
// The short transform is decimation in frequency by four, then by two where the length asks for it,
// and leaves its frequencies in the order that gives; the inverse is the same steps backward, so
// nothing is ever reordered. Its last step makes the later half of the rows alone.

#include <cstddef>

#include "structures.h"

#if defined(__GNUC__) && !defined(__clang__)
#define STRUCTURES_SCALAR __attribute__((optimize("no-tree-vectorize")))
#else
#define STRUCTURES_SCALAR
#endif

STRUCTURES_BEGIN_NAMESPACE


namespace {

    /// cos(2 pi k / 32) for k below 32, from its eight values.
    template <typename T>
    struct turn {
        static constexpr T a = static_cast<T>(0.98078528040323044913);
        static constexpr T b = static_cast<T>(0.92387953251128675613);
        static constexpr T c = static_cast<T>(0.83146961230254523708);
        static constexpr T d = static_cast<T>(0.70710678118654752440);
        static constexpr T e = static_cast<T>(0.55557023301960222474);
        static constexpr T f = static_cast<T>(0.38268343236508977173);
        static constexpr T g = static_cast<T>(0.19509032201612826785);

        static constexpr T cosine[32] = {T{1}, a,  b,    c,  d,  e,     f,  g,  T{0}, -g, -f,
                                         -e,   -d, -c,   -b, -a, T{-1}, -a, -b, -c,   -d, -e,
                                         -f,   -g, T{0}, g,  f,  e,     d,  c,  b,    a};
    };

    /// e^(-2 pi i k / 32).
    template <typename T>
    catenae::complex<T> root(std::size_t k) noexcept {
        return catenae::complex<T>{turn<T>::cosine[k % 32], turn<T>::cosine[(k + 8) % 32]};
    }

    /// Four rows to their sums and the sums' rotations, w the root of the first.
    template <typename T, bool Plain>
    STRUCTURES_SCALAR void forward_four(catenae::complex<T>* const*       y,
                                        const catenae::complex<T>* const* x, std::size_t k,
                                        std::size_t width) noexcept {
        using C     = catenae::complex<T>;
        const C  w1 = root<T>(k);
        const C  w2 = root<T>(2 * k);
        const C  w3 = root<T>(3 * k);
        const C* x0 = x[0];
        const C* x1 = x[1];
        const C* x2 = x[2];
        const C* x3 = x[3];
        C* const y0 = y[0];
        C* const y1 = y[1];
        C* const y2 = y[2];
        C* const y3 = y[3];
        for (std::size_t n = 0; n < width; ++n) {
            const T sr = x0[n].re + x2[n].re;
            const T si = x0[n].im + x2[n].im;
            const T dr = x0[n].re - x2[n].re;
            const T di = x0[n].im - x2[n].im;
            const T tr = x1[n].re + x3[n].re;
            const T ti = x1[n].im + x3[n].im;
            const T er = x1[n].re - x3[n].re;
            const T ei = x1[n].im - x3[n].im;
            y0[n]      = C{sr + tr, si + ti};
            const T ar = dr + ei; // d - i e
            const T ai = di - er;
            const T br = sr - tr;
            const T bi = si - ti;
            const T cr = dr - ei; // d + i e
            const T ci = di + er;
            if constexpr (Plain) {
                y1[n] = C{ar, ai};
                y2[n] = C{br, bi};
                y3[n] = C{cr, ci};
            }
            else {
                y1[n] = C{ar * w1.re - ai * w1.im, ar * w1.im + ai * w1.re};
                y2[n] = C{br * w2.re - bi * w2.im, br * w2.im + bi * w2.re};
                y3[n] = C{cr * w3.re - ci * w3.im, cr * w3.im + ci * w3.re};
            }
        }
    }

    /// forward_four() backward, times four; with `Late` its third and fourth rows alone, into y[2]
    /// and y[3].
    template <typename T, bool Plain, bool Late>
    STRUCTURES_SCALAR void inverse_four(catenae::complex<T>* const*       y,
                                        const catenae::complex<T>* const* x, std::size_t k,
                                        std::size_t width) noexcept {
        using C     = catenae::complex<T>;
        const C  w1 = root<T>(k); // its conjugate multiplies
        const C  w2 = root<T>(2 * k);
        const C  w3 = root<T>(3 * k);
        const C* x0 = x[0];
        const C* x1 = x[1];
        const C* x2 = x[2];
        const C* x3 = x[3];
        C* const y0 = y[0];
        C* const y1 = y[1];
        C* const y2 = y[2];
        C* const y3 = y[3];
        for (std::size_t n = 0; n < width; ++n) {
            T ar = x1[n].re;
            T ai = x1[n].im;
            T br = x2[n].re;
            T bi = x2[n].im;
            T cr = x3[n].re;
            T ci = x3[n].im;
            if constexpr (!Plain) {
                const T pr = ar * w1.re + ai * w1.im;
                const T pi = ai * w1.re - ar * w1.im;
                const T qr = br * w2.re + bi * w2.im;
                const T qi = bi * w2.re - br * w2.im;
                const T rr = cr * w3.re + ci * w3.im;
                const T ri = ci * w3.re - cr * w3.im;
                ar         = pr;
                ai         = pi;
                br         = qr;
                bi         = qi;
                cr         = rr;
                ci         = ri;
            }
            const T sr = x0[n].re + br;
            const T si = x0[n].im + bi;
            const T dr = x0[n].re - br;
            const T di = x0[n].im - bi;
            const T tr = ar + cr;
            const T ti = ai + ci;
            const T er = ar - cr;
            const T ei = ai - ci;
            if constexpr (!Late) {
                y0[n] = C{sr + tr, si + ti};
                y1[n] = C{dr - ei, di + er}; // d + i e
            }
            y2[n] = C{sr - tr, si - ti};
            y3[n] = C{dr + ei, di - er}; // d - i e
        }
    }

    /// Two rows to their sum and their difference.
    template <typename T>
    STRUCTURES_SCALAR void two(catenae::complex<T>* a, catenae::complex<T>* b,
                               std::size_t width) noexcept {
        for (std::size_t n = 0; n < width; ++n) {
            const catenae::complex<T> x = a[n];
            const catenae::complex<T> y = b[n];
            a[n]                        = catenae::complex<T>{x.re + y.re, x.im + y.im};
            b[n]                        = catenae::complex<T>{x.re - y.re, x.im - y.im};
        }
    }

    template <typename T>
    void short_forward_of(catenae::complex<T>* y, const catenae::complex<T>* const* rows,
                          std::size_t length, std::size_t width) noexcept {
        using C = catenae::complex<T>;
        for (std::size_t j = 0; j < length / 4; ++j) { // from the rows, wherever they are
            const std::size_t q     = length / 4;
            const C* const    x[4]  = {rows[j], rows[j + q], rows[j + 2 * q], rows[j + 3 * q]};
            C* const          to[4] = {y + j * width, y + (j + q) * width, y + (j + 2 * q) * width,
                                       y + (j + 3 * q) * width};
            if (j == 0) {
                forward_four<T, true>(to, x, 0, width);
            }
            else {
                forward_four<T, false>(to, x, j * (32 / length), width);
            }
        }
        std::size_t size = length / 4;
        for (; size >= 4; size /= 4) { // in place
            const std::size_t q = size / 4;
            for (std::size_t base = 0; base < length; base += size) {
                for (std::size_t j = 0; j < q; ++j) {
                    C* const at    = y + (base + j) * width;
                    C* const to[4] = {at, at + q * width, at + 2 * q * width, at + 3 * q * width};
                    const C* const x[4] = {to[0], to[1], to[2], to[3]};
                    if (j == 0) {
                        forward_four<T, true>(to, x, 0, width);
                    }
                    else {
                        forward_four<T, false>(to, x, j * (32 / size), width);
                    }
                }
            }
        }
        if (size == 2) {
            for (std::size_t base = 0; base < length; base += 2) {
                two(y + base * width, y + (base + 1) * width, width);
            }
        }
    }

    template <typename T>
    void short_inverse_of(catenae::complex<T>* const* rows, catenae::complex<T>* y,
                          std::size_t length, std::size_t width) noexcept {
        using C          = catenae::complex<T>;
        std::size_t size = 4;
        if (length == 8 || length == 32) {
            for (std::size_t base = 0; base < length; base += 2) {
                two(y + base * width, y + (base + 1) * width, width);
            }
            size = 8;
        }
        for (; size < length; size *= 4) {
            const std::size_t q = size / 4;
            for (std::size_t base = 0; base < length; base += size) {
                for (std::size_t j = 0; j < q; ++j) {
                    C* const at    = y + (base + j) * width;
                    C* const to[4] = {at, at + q * width, at + 2 * q * width, at + 3 * q * width};
                    const C* const x[4] = {to[0], to[1], to[2], to[3]};
                    if (j == 0) {
                        inverse_four<T, true, false>(to, x, 0, width);
                    }
                    else {
                        inverse_four<T, false, false>(to, x, j * (32 / size), width);
                    }
                }
            }
        }
        const std::size_t q = length / 4;
        for (std::size_t j = 0; j < q; ++j) {
            const C* const x[4]  = {y + j * width, y + (j + q) * width, y + (j + 2 * q) * width,
                                    y + (j + 3 * q) * width};
            C* const       to[4] = {nullptr, nullptr, rows[j], rows[j + q]};
            if (j == 0) {
                inverse_four<T, true, true>(to, x, 0, width);
            }
            else {
                inverse_four<T, false, true>(to, x, j * (32 / length), width);
            }
        }
    }

    template <typename T, bool Rising>
    STRUCTURES_SCALAR void ramp_of(catenae::complex<T>* y, const T* x, std::size_t stride,
                                   std::size_t hop) noexcept {
        const T length = static_cast<T>(hop);
        for (std::size_t n = 0; n < hop; n += 2) {
            const T a  = x[n * stride];
            const T b  = x[(n + 1) * stride];
            const T aw = a * (static_cast<T>(n + 1) / length);
            const T bw = b * (static_cast<T>(n + 2) / length);
            y[n / 2]   = Rising ? catenae::complex<T>{aw, bw} : catenae::complex<T>{a - aw, b - bw};
        }
    }

    template <typename T>
    STRUCTURES_SCALAR void join_of(catenae::complex<T>* y, catenae::complex<T>* tail,
                                   std::size_t bins) noexcept {
        for (std::size_t b = 0; b + 1 < bins; b += 2) {
            const catenae::complex<T> s = y[b];
            const catenae::complex<T> d = y[b + 1];
            y[b]                        = catenae::complex<T>{s.re + tail[b].re, s.im + tail[b].im};
            y[b + 1]    = catenae::complex<T>{d.re - tail[b + 1].re, d.im - tail[b + 1].im};
            tail[b]     = s;
            tail[b + 1] = d;
        }
        const catenae::complex<T> s = y[bins - 1]; // Hop is even: the last is an even bin
        y[bins - 1]    = catenae::complex<T>{s.re + tail[bins - 1].re, s.im + tail[bins - 1].im};
        tail[bins - 1] = s;
    }

} // namespace


void rising(catenae::complex<float>* y, const float* x, std::size_t stride,
            std::size_t hop) noexcept {
    ramp_of<float, true>(y, x, stride, hop);
}


void rising(catenae::complex<double>* y, const double* x, std::size_t stride,
            std::size_t hop) noexcept {
    ramp_of<double, true>(y, x, stride, hop);
}


void falling(catenae::complex<float>* y, const float* x, std::size_t stride,
             std::size_t hop) noexcept {
    ramp_of<float, false>(y, x, stride, hop);
}


void falling(catenae::complex<double>* y, const double* x, std::size_t stride,
             std::size_t hop) noexcept {
    ramp_of<double, false>(y, x, stride, hop);
}


void join(catenae::complex<float>* y, catenae::complex<float>* tail, std::size_t bins) noexcept {
    join_of(y, tail, bins);
}


void join(catenae::complex<double>* y, catenae::complex<double>* tail, std::size_t bins) noexcept {
    join_of(y, tail, bins);
}


void short_forward(catenae::complex<float>* y, const catenae::complex<float>* const* rows,
                   std::size_t length, std::size_t width) noexcept {
    short_forward_of(y, rows, length, width);
}


void short_forward(catenae::complex<double>* y, const catenae::complex<double>* const* rows,
                   std::size_t length, std::size_t width) noexcept {
    short_forward_of(y, rows, length, width);
}


void short_inverse_late(catenae::complex<float>* const* rows, catenae::complex<float>* y,
                        std::size_t length, std::size_t width) noexcept {
    short_inverse_of(rows, y, length, width);
}


void short_inverse_late(catenae::complex<double>* const* rows, catenae::complex<double>* y,
                        std::size_t length, std::size_t width) noexcept {
    short_inverse_of(rows, y, length, width);
}


STRUCTURES_END_NAMESPACE
