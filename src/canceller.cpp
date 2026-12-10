/// @file canceller.cpp
/// @brief The canceller's per-bin loops and sums (detail/canceller_kernel.h), in float and in
/// double.
//
// Copyright 2026 Timothy Place
//
// MuTap's diagonal frequency-domain Kalman filter (`include/mutap/fd_kalman.h`) and its chain's
// receive tracker and comparators (`include/mutap/postfilter.h`), at c6ce7a7 (NOTICE.md), each
// expression as MuTap writes it, so that the canceller's bits are MuTap's own. Compiled at
// contraction off, as the core is.

#include <cmath>
#include <cstddef>

#include "catenae/detail/canceller_kernel.h"

// Under GCC the loops are kept scalar: GCC 13 vectorizes a complex product for the Cortex-M55
// into MVE's VCMUL and VCMLA, whose accumulation is fused though the core is built with
// contraction off (the FFT FIR's float output differed on that key alone, Bench run
// 46021806011). Clang does not vectorize them so on the targets CI builds.
#if defined(__GNUC__) && !defined(__clang__)
#define CATENAE_CANCELLER_SCALAR __attribute__((optimize("no-tree-vectorize")))
#else
#define CATENAE_CANCELLER_SCALAR
#endif

CATENAE_BEGIN_NAMESPACE


namespace detail {

    template <typename T>
    CATENAE_CANCELLER_SCALAR T canceller_energy(const T* x, std::size_t n) noexcept {
        T s = T(0);
        for (std::size_t i = 0; i < n; ++i) {
            s += x[i] * x[i];
        }
        return s;
    }

    template <typename T>
    CATENAE_CANCELLER_SCALAR T canceller_energy_strided(const T* x, std::size_t n, std::size_t stride) noexcept {
        T s = T(0);
        for (std::size_t i = 0; i < n; ++i) {
            s += x[i * stride] * x[i * stride];
        }
        return s;
    }

    template <typename T>
    CATENAE_CANCELLER_SCALAR T canceller_sum(const T* x, std::size_t n) noexcept {
        T s = T(0);
        for (std::size_t i = 0; i < n; ++i) {
            s += x[i];
        }
        return s;
    }

    template <typename T>
    void canceller_reset_variance(T* variance, std::size_t refs, std::size_t partitions, std::size_t bins, T initial,
                                  T decay) noexcept {
        for (std::size_t r = 0; r < refs; ++r) {
            T p0 = initial;
            for (std::size_t p = 0; p < partitions; ++p) {
                T* const row = variance + (r * partitions + p) * bins;
                for (std::size_t k = 0; k < bins; ++k) {
                    row[k] = p0;
                }
                p0 *= decay;
            }
        }
    }

    template <typename T>
    void canceller_reinflate(T* variance, std::size_t refs, std::size_t partitions, std::size_t bins, T initial,
                             T decay) noexcept {
        for (std::size_t r = 0; r < refs; ++r) {
            T p0 = initial;
            for (std::size_t p = 0; p < partitions; ++p) {
                T* const row = variance + (r * partitions + p) * bins;
                for (std::size_t k = 0; k < bins; ++k) {
                    row[k] = row[k] < p0 ? p0 : row[k];
                }
                p0 *= decay;
            }
        }
    }

    template <typename T>
    CATENAE_CANCELLER_SCALAR void canceller_novelty(const complex<T>* newest, const complex<T>* previous,
                                                    complex<T>* numerator, T* denominator, T* discount,
                                                    std::size_t half, const canceller_numbers<T>& n) noexcept {
        const T    bc     = n.novelty_smoothing;
        const T    ob     = T(1) - bc;
        const auto update = [&](std::size_t bin, T nr, T ni, T mag) noexcept {
            numerator[bin].re = bc * numerator[bin].re + ob * nr;
            numerator[bin].im = bc * numerator[bin].im + ob * ni;
            denominator[bin]  = bc * denominator[bin] + ob * mag;
            const T num       = numerator[bin].re * numerator[bin].re + numerator[bin].im * numerator[bin].im;
            const T den       = denominator[bin] * denominator[bin] + n.regularization;
            T       nu        = T(1) - num / den;
            nu                = nu < n.novelty_floor ? n.novelty_floor : nu;
            discount[bin]     = nu > T(1) ? T(1) : nu;
        };
        const T d0 = newest[0].re * previous[0].re;
        update(0, d0, T(0), d0 < T(0) ? -d0 : d0);
        const T dn = newest[half].re * previous[half].re;
        update(half, dn, T(0), dn < T(0) ? -dn : dn);
        for (std::size_t k = 1; k < half; ++k) {
            const T ar = newest[k].re;
            const T ai = newest[k].im;
            const T br = previous[k].re;
            const T bi = previous[k].im;
            update(k, ar * br + ai * bi, ai * br - ar * bi, std::sqrt((ar * ar + ai * ai) * (br * br + bi * bi)));
        }
    }

    template <typename T>
    CATENAE_CANCELLER_SCALAR bool canceller_concentrated(const complex<T>* u, std::size_t half, T guard,
                                                         T regularization) noexcept {
        T          top[4] = {T(0), T(0), T(0), T(0)};
        T          total  = T(0);
        const auto feed   = [&](T p2) noexcept {
            total += p2;
            if (p2 > top[3]) {
                top[3] = p2;
                for (int j = 3; j > 0 && top[j] > top[j - 1]; --j) {
                    const T t  = top[j - 1];
                    top[j - 1] = top[j];
                    top[j]     = t;
                }
            }
        };
        feed(u[0].re * u[0].re);
        feed(u[half].re * u[half].re);
        for (std::size_t k = 1; k < half; ++k) {
            feed(u[k].re * u[k].re + u[k].im * u[k].im);
        }
        const T concentration = (top[0] + top[1] + top[2] + top[3]) / (total + regularization);
        return total > regularization && concentration > guard;
    }

    template <typename T>
    CATENAE_CANCELLER_SCALAR void canceller_mac(complex<T>* y, const complex<T>* a, const complex<T>* b,
                                                std::size_t half) noexcept {
        y[0].re += a[0].re * b[0].re;
        y[half].re += a[half].re * b[half].re;
        for (std::size_t k = 1; k < half; ++k) {
            const T ar = a[k].re;
            const T ai = a[k].im;
            const T br = b[k].re;
            const T bi = b[k].im;
            y[k].re += ar * br - ai * bi;
            y[k].im += ar * bi + ai * br;
        }
    }

    namespace {

        /// The near-end power, or the error's own past the transient floor, plus the
        /// regularization (MuTap's `inst_floor`).
        template <typename T>
        T innovation_floor(T psi, T inst, const canceller_numbers<T>& n) noexcept {
            const T psi_eff = (inst > n.transient_floor * psi && n.transient_floor > T(0)) ? inst : psi;
            return psi_eff + n.regularization;
        }

    } // namespace

    template <typename T>
    CATENAE_CANCELLER_SCALAR void canceller_floor(T* denominator, const T* noise, const complex<T>* error,
                                                  std::size_t half, const canceller_numbers<T>& n) noexcept {
        denominator[0]    = innovation_floor(noise[0], error[0].re * error[0].re, n);
        denominator[half] = innovation_floor(noise[half], error[half].re * error[half].re, n);
        for (std::size_t k = 1; k < half; ++k) {
            const T er     = error[k].re;
            const T ei     = error[k].im;
            denominator[k] = innovation_floor(noise[k], er * er + ei * ei, n);
        }
    }

    template <typename T>
    CATENAE_CANCELLER_SCALAR void canceller_predict(T* variance, T* denominator, const complex<T>* u,
                                                    const complex<T>* w, std::size_t half, T a2, T q) noexcept {
        variance[0]    = a2 * variance[0] + q * w[0].re * w[0].re;
        variance[half] = a2 * variance[half] + q * w[half].re * w[half].re;
        denominator[0] += u[0].re * u[0].re * variance[0];
        denominator[half] += u[half].re * u[half].re * variance[half];
        for (std::size_t k = 1; k < half; ++k) {
            const T hr  = w[k].re;
            const T hi  = w[k].im;
            variance[k] = a2 * variance[k] + q * (hr * hr + hi * hi);
            const T ur  = u[k].re;
            const T ui  = u[k].im;
            denominator[k] += (ur * ur + ui * ui) * variance[k];
        }
    }

    template <typename T>
    CATENAE_CANCELLER_SCALAR void canceller_correct(complex<T>* w, T* variance, const T* denominator,
                                                    const complex<T>* u, const complex<T>* error, const T* discount,
                                                    std::size_t half) noexcept {
        {
            const T g  = variance[0] / denominator[0];
            const T nu = discount != nullptr ? discount[0] : T(1);
            w[0].re += g * u[0].re * error[0].re;
            variance[0] *= T(1) - T(0.5) * g * u[0].re * u[0].re * nu;
        }
        {
            const T g  = variance[half] / denominator[half];
            const T nu = discount != nullptr ? discount[half] : T(1);
            w[half].re += g * u[half].re * error[half].re;
            variance[half] *= T(1) - T(0.5) * g * u[half].re * u[half].re * nu;
        }
        for (std::size_t k = 1; k < half; ++k) {
            const T g  = variance[k] / denominator[k];
            const T ur = u[k].re;
            const T ui = u[k].im;
            const T er = error[k].re;
            const T ei = error[k].im;
            const T nu = discount != nullptr ? discount[k] : T(1);
            w[k].re += g * (ur * er + ui * ei);
            w[k].im += g * (ur * ei - ui * er);
            variance[k] *= T(1) - T(0.5) * g * (ur * ur + ui * ui) * nu;
        }
    }

    template <typename T>
    CATENAE_CANCELLER_SCALAR void canceller_smooth_noise(T* noise, const complex<T>* error, std::size_t half,
                                                         T beta) noexcept {
        const T one_beta = T(1) - beta;
        noise[0]         = beta * noise[0] + one_beta * error[0].re * error[0].re;
        noise[half]      = beta * noise[half] + one_beta * error[half].re * error[half].re;
        for (std::size_t k = 1; k < half; ++k) {
            const T er = error[k].re;
            const T ei = error[k].im;
            noise[k]   = beta * noise[k] + one_beta * (er * er + ei * ei);
        }
    }

    template <typename T>
    bool canceller_receive(T& floor, T power, T ratio) noexcept {
        const T a = power < floor ? T(0.7) : T(0.999);
        floor += (T(1) - a) * (power - floor);
        return power > ratio * floor + T(1e-20);
    }

    template <typename T>
    void canceller_smooth_power(T& smoothed, T power, T beta) noexcept {
        smoothed += (T(1) - beta) * (power - smoothed);
    }

    template <typename T>
    bool canceller_shadow_wins(T main, T shadow, T ratio, T regularization) noexcept {
        return !(main <= ratio * shadow + regularization);
    }

    template <typename T>
    T canceller_explained(T estimate, T microphone) noexcept {
        return estimate / (microphone + T(1e-20));
    }

#define CATENAE_CANCELLER_INSTANTIATE(T)                                                                               \
    template T    canceller_energy<T>(const T*, std::size_t) noexcept;                                                 \
    template T    canceller_energy_strided<T>(const T*, std::size_t, std::size_t) noexcept;                            \
    template T    canceller_sum<T>(const T*, std::size_t) noexcept;                                                    \
    template void canceller_reset_variance<T>(T*, std::size_t, std::size_t, std::size_t, T, T) noexcept;               \
    template void canceller_reinflate<T>(T*, std::size_t, std::size_t, std::size_t, T, T) noexcept;                    \
    template void canceller_novelty<T>(const complex<T>*, const complex<T>*, complex<T>*, T*, T*, std::size_t,         \
                                       const canceller_numbers<T>&) noexcept;                                          \
    template bool canceller_concentrated<T>(const complex<T>*, std::size_t, T, T) noexcept;                            \
    template void canceller_mac<T>(complex<T>*, const complex<T>*, const complex<T>*, std::size_t) noexcept;           \
    template void canceller_floor<T>(T*, const T*, const complex<T>*, std::size_t,                                     \
                                     const canceller_numbers<T>&) noexcept;                                            \
    template void canceller_predict<T>(T*, T*, const complex<T>*, const complex<T>*, std::size_t, T, T) noexcept;      \
    template void canceller_correct<T>(complex<T>*, T*, const T*, const complex<T>*, const complex<T>*, const T*,      \
                                       std::size_t) noexcept;                                                          \
    template void canceller_smooth_noise<T>(T*, const complex<T>*, std::size_t, T) noexcept;                           \
    template bool canceller_receive<T>(T&, T, T) noexcept;                                                             \
    template void canceller_smooth_power<T>(T&, T, T) noexcept;                                                        \
    template bool canceller_shadow_wins<T>(T, T, T, T) noexcept;                                                       \
    template T    canceller_explained<T>(T, T) noexcept;

    CATENAE_CANCELLER_INSTANTIATE(float)
    CATENAE_CANCELLER_INSTANTIATE(double)

#undef CATENAE_CANCELLER_INSTANTIATE

} // namespace detail


CATENAE_END_NAMESPACE
