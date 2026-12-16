/// @file prewhitening.cpp
/// @brief The canceller's prewhitening (detail/prewhitening_kernel.h), in float and in double.
//
// Copyright 2026 Timothy Place
//
// MuTap's near-end models (`include/mutap/lpc.h`: `autocorrelation`, `levinson`, `lpc_predictor`,
// `speech_predictor` and `warped_lpc_predictor`), at c6ce7a7 (NOTICE.md), each expression as MuTap
// writes it, so that a prewhitened canceller's bits are MuTap's `pem_afc`'s; the tests MuTap makes
// in double (a value's finiteness, a reflection coefficient's magnitude against 1) are made in the
// function's own type, which answers them the same. The pitch search is catenae's own: MuTap sums
// each lag's three products over the window, and here the cross term is the residual's
// autocorrelation by transform and the two powers prefix and suffix sums (the design's 10.1); its
// normalization is the one square root, which IEEE 754 rounds exactly. Compiled at contraction off,
// as the core is.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/detail/prewhitening_kernel.h"

// Under GCC the loops are kept scalar, as the canceller's are (src/canceller.cpp says why).
#if defined(__GNUC__) && !defined(__clang__)
#define CATENAE_PREWHITENING_SCALAR __attribute__((optimize("no-tree-vectorize")))
#else
#define CATENAE_PREWHITENING_SCALAR
#endif

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        /// Whether a value is finite, without the maths library.
        template <typename T>
        bool prewhitening_finite(T x) noexcept {
            return x <= std::numeric_limits<T>::max() && x >= -std::numeric_limits<T>::max();
        }

        /// The short-term residual of n values through the model `a` of `order`, from rest.
        template <typename T>
        CATENAE_PREWHITENING_SCALAR void prewhitening_short_term(const T* x, std::size_t n, const T* a,
                                                                 std::size_t order, T* residual) noexcept {
            for (std::size_t i = 0; i < n; ++i) {
                T acc = x[i];
                for (std::size_t j = 1; j <= order && j <= i; ++j) {
                    acc += a[j] * x[i - j];
                }
                residual[i] = acc;
            }
        }

        /// A gain held within the largest, either sign.
        template <typename T>
        T prewhitening_held(T beta, T largest) noexcept {
            return beta < -largest ? -largest : (largest < beta ? largest : beta);
        }

    } // namespace


    template <typename T>
    CATENAE_PREWHITENING_SCALAR void prewhitening_autocorrelation(const T* x, std::size_t n, T* r,
                                                                  std::size_t lags) noexcept {
        for (std::size_t k = 0; k <= lags; ++k) {
            T acc = T(0);
            for (std::size_t i = k; i < n; ++i) {
                acc += x[i] * x[i - k];
            }
            r[k] = acc;
        }
    }


    template <typename T>
    CATENAE_PREWHITENING_SCALAR std::size_t prewhitening_levinson(const T* r, std::size_t order, T* a, T* scratch,
                                                                  T ridge) noexcept {
        a[0] = T(1);
        for (std::size_t j = 1; j <= order; ++j) {
            a[j] = T(0);
        }
        const T r0 = r[0] * (T(1) + ridge);
        if (!(r0 > T(0)) || !prewhitening_finite(r0)) {
            return 0; // silence or garbage: the identity
        }
        T err = r0;
        for (std::size_t i = 1; i <= order; ++i) {
            T acc = r[i];
            for (std::size_t j = 1; j < i; ++j) {
                acc += a[j] * r[i - j];
            }
            const T k = -acc / err;
            if (!prewhitening_finite(k) || k >= T(1) || k <= T(-1)) {
                return i - 1;
            }
            for (std::size_t j = 1; j < i; ++j) {
                scratch[j] = a[j] + k * a[i - j];
            }
            for (std::size_t j = 1; j < i; ++j) {
                a[j] = scratch[j];
            }
            a[i] = k;
            err *= T(1) - k * k;
            if (!(err > T(0))) {
                return i;
            }
        }
        return order;
    }


    template <typename T>
    CATENAE_PREWHITENING_SCALAR void prewhitening_warped_autocorrelation(const T* x, std::size_t n, T* r,
                                                                         std::size_t order, T warping, T* first,
                                                                         T* second) noexcept {
        T* before = first;
        T* after  = second;
        for (std::size_t i = 0; i < n; ++i) {
            before[i] = x[i];
        }
        T r0 = T(0);
        for (std::size_t i = 0; i < n; ++i) {
            r0 += x[i] * x[i];
        }
        r[0]      = r0;
        const T l = warping;
        for (std::size_t k = 1; k <= order; ++k) {
            T s   = T(0);
            T acc = T(0);
            for (std::size_t i = 0; i < n; ++i) {
                const T v = before[i];
                const T y = -l * v + s;
                s         = v + l * y;
                after[i]  = y;
                acc += x[i] * y;
            }
            r[k]           = acc;
            T* const swept = before;
            before         = after;
            after          = swept;
        }
    }


    template <typename T>
    void prewhitening_fit(const T* x, std::size_t n, std::size_t order, T ridge, T* a, T* r, T* scratch) noexcept {
        prewhitening_autocorrelation(x, n, r, order);
        const std::size_t reached = prewhitening_levinson(r, order, a, scratch, ridge);
        for (std::size_t j = reached + 1; j <= order; ++j) {
            a[j] = T(0);
        }
    }


    template <typename T>
    void prewhitening_warped_fit(const T* x, std::size_t n, std::size_t order, T ridge, T warping, T* a, T* r,
                                 T* scratch, T* first, T* second) noexcept {
        prewhitening_warped_autocorrelation(x, n, r, order, warping, first, second);
        const std::size_t reached = prewhitening_levinson(r, order, a, scratch, ridge);
        for (std::size_t j = reached + 1; j <= order; ++j) {
            a[j] = T(0);
        }
    }


    template <typename T>
    CATENAE_PREWHITENING_SCALAR void prewhitening_correlation_frame(const T* x, std::size_t n, const T* a,
                                                                    std::size_t order, T* residual, complex<T>* frame,
                                                                    std::size_t bins) noexcept {
        prewhitening_short_term(x, n, a, order, residual);
        for (std::size_t j = 0; j < bins; ++j) {
            const std::size_t i = 2 * j;
            frame[j].re         = i < n ? residual[i] : T(0);
            frame[j].im         = i + 1 < n ? residual[i + 1] : T(0);
        }
    }


    template <typename T>
    CATENAE_PREWHITENING_SCALAR void prewhitening_power(complex<T>* frame, std::size_t bins) noexcept {
        for (std::size_t k = 0; k < bins; ++k) {
            const T re  = frame[k].re;
            const T im  = frame[k].im;
            frame[k].re = re * re + im * im;
            frame[k].im = T(0);
        }
    }


    template <typename T>
    CATENAE_PREWHITENING_SCALAR prewhitening_pitch<T>
    prewhitening_select(const T* residual, std::size_t n, const complex<T>* correlation, T scale, std::size_t shortest,
                        std::size_t longest, T voicing, T largest) noexcept {
        prewhitening_pitch<T> found{0u, T(0)};
        if (shortest < 1 || n < 2 * shortest) {
            return found;
        }
        const std::size_t last = longest < n / 2 ? longest : n / 2;
        if (last < shortest) {
            return found;
        }
        // The powers at the longest lag, of x[i] from it to the end and of x[i - lag] from the
        // start; each shorter lag adds one value to each, so neither is a difference.
        T now  = T(0);
        T back = T(0);
        for (std::size_t i = last; i < n; ++i) {
            now += residual[i] * residual[i];
        }
        for (std::size_t i = 0; i < n - last; ++i) {
            back += residual[i] * residual[i];
        }
        T           best       = T(0);
        std::size_t best_lag   = 0;
        T           best_cross = T(0);
        T           best_back  = T(0);
        for (std::size_t lag = last;; --lag) {
            const complex<T>& pair  = correlation[lag / 2];
            const T           cross = scale * ((lag % 2 == 0) ? pair.re : pair.im);
            if (now > T(0) && back > T(0)) {
                const T denominator = std::sqrt(now * back);
                if (denominator > T(0)) { // a product that underflowed, on a residual all but silent
                    const T rho = cross / denominator;
                    if (rho >= best && rho > T(0)) { // a tie goes to the shorter lag
                        best       = rho;
                        best_lag   = lag;
                        best_cross = cross;
                        best_back  = back;
                    }
                }
            }
            if (lag == shortest) {
                break;
            }
            now += residual[lag - 1] * residual[lag - 1];
            back += residual[n - lag] * residual[n - lag];
        }
        if (best > voicing) {
            found.lag  = static_cast<std::uint32_t>(best_lag);
            found.gain = prewhitening_held(best_cross / best_back, largest);
        }
        return found;
    }


    template <typename T>
    CATENAE_PREWHITENING_SCALAR void prewhitening_filter(const T* a, std::size_t order, T* history, const T* in,
                                                         std::size_t stride, T* out, std::size_t n) noexcept {
        const std::size_t m = order;
        for (std::size_t i = 0; i < n; ++i) {
            T acc = in[i * stride];
            for (std::size_t j = 1; j <= m; ++j) {
                const T past = (i >= j) ? in[(i - j) * stride] : history[m - (j - i)];
                acc += a[j] * past;
            }
            out[i] = acc;
        }
        for (std::size_t j = 0; j < m; ++j) { // the last m inputs, oldest first
            const std::size_t back = m - j;
            history[j]             = (n >= back) ? in[(n - back) * stride] : history[j + n];
        }
    }


    template <typename T>
    CATENAE_PREWHITENING_SCALAR void prewhitening_long_term(T* out, std::size_t n, std::size_t lag, T gain, T* ring,
                                                            std::size_t size, std::uint32_t& at) noexcept {
        std::size_t pos = at;
        for (std::size_t i = 0; i < n; ++i) {
            const T st = out[i];
            if (lag != 0) {
                out[i] = st - gain * ring[(pos + size - lag) % size];
            }
            ring[pos] = st;
            pos       = (pos + 1) % size;
        }
        at = static_cast<std::uint32_t>(pos);
    }


    template <typename T>
    CATENAE_PREWHITENING_SCALAR void prewhitening_warped_filter(const T* a, std::size_t order, T warping, T* sections,
                                                                const T* in, std::size_t stride, T* out,
                                                                std::size_t n) noexcept {
        const T l = warping;
        for (std::size_t i = 0; i < n; ++i) {
            T prev = in[i * stride];
            T acc  = in[i * stride];
            for (std::size_t j = 0; j < order; ++j) {
                const T y   = -l * prev + sections[j];
                sections[j] = prev + l * y;
                acc += a[j + 1] * y;
                prev = y;
            }
            out[i] = acc;
        }
    }


// The two formats; nothing else is compiled.
/// Each function in T.
#define CATENAE_PREWHITENING_INSTANTIATE(T)                                                                            \
    template void        prewhitening_autocorrelation<T>(const T*, std::size_t, T*, std::size_t) noexcept;             \
    template std::size_t prewhitening_levinson<T>(const T*, std::size_t, T*, T*, T) noexcept;                          \
    template void prewhitening_warped_autocorrelation<T>(const T*, std::size_t, T*, std::size_t, T, T*, T*) noexcept;  \
    template void prewhitening_fit<T>(const T*, std::size_t, std::size_t, T, T*, T*, T*) noexcept;                     \
    template void prewhitening_warped_fit<T>(const T*, std::size_t, std::size_t, T, T, T*, T*, T*, T*, T*) noexcept;   \
    template void prewhitening_correlation_frame<T>(const T*, std::size_t, const T*, std::size_t, T*, complex<T>*,     \
                                                    std::size_t) noexcept;                                             \
    template void prewhitening_power<T>(complex<T>*, std::size_t) noexcept;                                            \
    template prewhitening_pitch<T> prewhitening_select<T>(const T*, std::size_t, const complex<T>*, T, std::size_t,    \
                                                          std::size_t, T, T) noexcept;                                 \
    template void prewhitening_filter<T>(const T*, std::size_t, T*, const T*, std::size_t, T*, std::size_t) noexcept;  \
    template void prewhitening_long_term<T>(T*, std::size_t, std::size_t, T, T*, std::size_t,                          \
                                            std::uint32_t&) noexcept;                                                  \
    template void prewhitening_warped_filter<T>(const T*, std::size_t, T, T*, const T*, std::size_t, T*,               \
                                                std::size_t) noexcept;

    CATENAE_PREWHITENING_INSTANTIATE(float)
    CATENAE_PREWHITENING_INSTANTIATE(double)

#undef CATENAE_PREWHITENING_INSTANTIATE

} // namespace detail


CATENAE_END_NAMESPACE
