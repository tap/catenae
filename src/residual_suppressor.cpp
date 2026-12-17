/// @file residual_suppressor.cpp
/// @brief The residual suppressor's per-bin passes and its receive guard
/// (detail/suppressor_kernel.h), in float and in double.
//
// Copyright 2026 Timothy Place
//
// MuTap's `residual_suppressor::process_block` (`include/mutap/postfilter.h`), its three passes in
// the branching form x86-64 builds, and its chain's receive tracker and guard (`aec_chain`'s
// `track_receive_activity` and `apply_guard`), at c6ce7a7 (NOTICE.md), each expression as MuTap
// writes it; its window is catenae's periodic Hann and its fill `noise`'s draw, where MuTap's were
// its symmetric Hann and its own scaling of the word, so its bits are no longer MuTap's
// (docs/design/cancellers.md 12.8). Compiled at contraction off, as the core is.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/detail/suppressor_kernel.h"
#include "catenae/detail/xorshift.h"

// Under GCC the loops are kept scalar, as the canceller's are: GCC 13 vectorizes a complex product
// for the Cortex-M55 into MVE's VCMUL and VCMLA, whose accumulation is fused though the core is
// built with contraction off.
#if defined(__GNUC__) && !defined(__clang__)
#define CATENAE_SUPPRESSOR_SCALAR __attribute__((optimize("no-tree-vectorize")))
#else
#define CATENAE_SUPPRESSOR_SCALAR
#endif

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        /// The fill's next draw, as `noise` draws: the generator's top 24 bits centred, inside
        /// (-1, 1), its mean exactly 0 and every value exact in `float`.
        template <typename T>
        T next_noise(std::uint32_t& x) noexcept {
            return static_cast<T>(xorshift32_centred(x)) * static_cast<T>(k_xorshift_unit);
        }

        /// Value i of the n held in a frame.
        template <typename T>
        T value_at(const complex<T>* frame, std::size_t i) noexcept {
            const complex<T>& c = frame[i / 2];
            return (i % 2) == 0 ? c.re : c.im;
        }

        /// Value i of the n held in a frame, set.
        template <typename T>
        void set_value(complex<T>* frame, std::size_t i, T v) noexcept {
            complex<T>& c = frame[i / 2];
            if ((i % 2) == 0) {
                c.re = v;
            }
            else {
                c.im = v;
            }
        }

    } // namespace

    template <typename T>
    CATENAE_SUPPRESSOR_SCALAR void suppressor_frames(const T* window, const T* residual, const T* estimate,
                                                     complex<T>* plain, complex<T>* mic, complex<T>* echo,
                                                     std::size_t n) noexcept {
        for (std::size_t i = 0; i < n / 2; ++i) {
            const std::size_t a  = 2 * i;
            const std::size_t b  = 2 * i + 1;
            const T           wa = a <= n / 2 ? window[a] : window[n - a]; // the half, mirrored
            const T           wb = b <= n / 2 ? window[b] : window[n - b];
            plain[i]             = {residual[a], residual[b]};
            // d = e + yhat reconstructs the microphone, the discriminator's left-hand signal.
            mic[i]  = {wa * (residual[a] + estimate[a]), wb * (residual[b] + estimate[b])};
            echo[i] = {wa * estimate[a], wb * estimate[b]};
        }
        plain[n / 2] = {T(0), T(0)};
        mic[n / 2]   = {T(0), T(0)};
        echo[n / 2]  = {T(0), T(0)};
    }

    namespace {

        /// The least echo power a bin's estimate holds: below it nothing is suppressed.
        template <typename T>
        constexpr T k_eps = T(1e-20);

        /// A bin's spectra smoothed by MuTap's one pole, its microphone `d`, its estimate `y` and
        /// their powers: the coherence of the microphone with the estimate, from the smoothed
        /// complex cross-spectrum, near 1 in single talk, diluted by a near end, and 0 where no
        /// echo is estimated.
        template <typename T>
        CATENAE_SUPPRESSOR_SCALAR T smoothed_coherence(const complex<T>& d, const complex<T>& y, T pd, T py, T pe,
                                                       const suppressor_spectra<T>& s, std::size_t k, T a_r) noexcept {
            s.cross[k].re += (T(1) - a_r) * ((d.re * y.re + d.im * y.im) - s.cross[k].re);
            s.cross[k].im += (T(1) - a_r) * ((d.im * y.re - d.re * y.im) - s.cross[k].im);
            s.mic[k] += (T(1) - a_r) * (pd - s.mic[k]);
            s.echo[k] += (T(1) - a_r) * (py - s.echo[k]);
            s.residual[k] += (T(1) - a_r) * (pe - s.residual[k]);

            T coh = (s.cross[k].re * s.cross[k].re + s.cross[k].im * s.cross[k].im) / (s.mic[k] * s.echo[k] + k_eps<T>);
            coh   = coh > T(1) ? T(1) : coh;
            if (s.echo[k] <= k_eps<T> * T(100)) {
                coh = T(0); // no estimated echo: nothing to suppress
            }
            return coh;
        }


        /// The Wiener gain on E, the instantaneous |E|^2 where it exceeds the smoothed, held
        /// between the floor and 1.
        template <typename T>
        CATENAE_SUPPRESSOR_SCALAR T wiener_gain(T pe, const suppressor_spectra<T>& s, std::size_t k,
                                                const residual_suppressor_numbers<T>& n) noexcept {
            const T se = s.residual[k] > pe ? s.residual[k] : pe;
            T       r  = s.leakage[k] * s.echo[k] / (se + k_eps<T>);
            r          = r > T(1) ? T(1) : r;
            const T g  = T(1) - n.over_subtraction * r;
            return g < n.suppression_floor ? n.suppression_floor : (g > T(1) ? T(1) : g);
        }


        /// A low bin's certification counted while an echo is estimated, and its gain held to the
        /// low band's floor until it is certified: the near end protected.
        template <typename T>
        CATENAE_SUPPRESSOR_SCALAR T low_band_gain(T g, T coh, const suppressor_spectra<T>& s, std::size_t k,
                                                  const residual_suppressor_numbers<T>& n) noexcept {
            if (s.echo[k] > k_eps<T> * T(100)) { // an echo estimate present
                if (coh > n.leakage_gate) {
                    if (s.certified[k] < n.low_band_certify) {
                        ++s.certified[k];
                    }
                }
                else {
                    s.certified[k] = 0; // contaminated: capped again
                }
            }
            return (s.certified[k] < n.low_band_certify && g < n.low_band_floor) ? n.low_band_floor : g;
        }


        /// A bin's gain smoothed toward `g`: open at once past the snap, else by the attack toward
        /// more suppression and the release toward less.
        template <typename T>
        CATENAE_SUPPRESSOR_SCALAR void smoothed_gain(T g, const suppressor_spectra<T>& s, std::size_t k,
                                                     const residual_suppressor_numbers<T>& n) noexcept {
            if (n.release_snap > T(0) && g > n.release_snap * s.gain[k]) {
                s.gain[k] = g; // the release snap: open now
            }
            else {
                const T a_g = g < s.gain[k] ? n.gain_attack : n.gain_release;
                s.gain[k] += (T(1) - a_g) * (g - s.gain[k]);
            }
        }

    } // namespace

    template <typename T>
    CATENAE_SUPPRESSOR_SCALAR T suppressor_estimate(const complex<T>* mic, const complex<T>* echo,
                                                    const suppressor_spectra<T>& s, std::size_t bins,
                                                    const residual_suppressor_numbers<T>& n) noexcept {
        const T eps     = k_eps<T>;
        const T a_r     = n.leakage_smoothing;
        T       sum_syy = T(0);
        T       sum_sdd = T(0);
        for (std::size_t k = 0; k < bins; ++k) {
            const complex<T>& d = mic[k];
            const complex<T>& y = echo[k];

            const T pd = d.re * d.re + d.im * d.im + eps;
            const T py = y.re * y.re + y.im * y.im + eps;
            // E = D - Yhat by the windowed transform's linearity.
            const T e_re = d.re - y.re;
            const T e_im = d.im - y.im;
            const T pe   = e_re * e_re + e_im * e_im + eps;
            sum_syy += py;
            sum_sdd += pd;
            const T coh = smoothed_coherence(d, y, pd, py, pe, s, k, a_r);

            // The leakage, learned only while the coherence certifies the bin.
            if (coh > n.leakage_gate) {
                const T lam = s.residual[k] / (s.echo[k] + eps);
                s.leakage[k] += (T(1) - a_r) * (lam - s.leakage[k]);
            }
            T g = wiener_gain(pe, s, k, n);
            if (k < n.low_band_bins) {
                g = low_band_gain(g, coh, s, k, n);
            }
            smoothed_gain(g, s, k, n);
        }
        return sum_syy / (sum_sdd + eps);
    }

    template <typename T>
    CATENAE_SUPPRESSOR_SCALAR void suppressor_gain_frame(const T* gain, complex<T>* frame, std::size_t bins) noexcept {
        for (std::size_t k = 0; k < bins; ++k) {
            frame[k] = {gain[k], T(0)};
        }
    }

    template <typename T>
    CATENAE_SUPPRESSOR_SCALAR void suppressor_taps(const complex<T>* impulse, complex<T>* taps, std::size_t n,
                                                   std::size_t hop) noexcept {
        // h[tau] = g[(tau - hop) mod n] for tau below 2 hop: the response centred at tap hop, cut
        // rectangular, as MuTap's is.
        for (std::size_t tau = 0; tau < 2 * hop; ++tau) {
            set_value(taps, tau, value_at(impulse, (tau + n - hop) % n));
        }
        for (std::size_t tau = 2 * hop; tau < n; ++tau) {
            set_value(taps, tau, T(0));
        }
        taps[n / 2] = {T(0), T(0)};
    }

    template <typename T>
    CATENAE_SUPPRESSOR_SCALAR void
    suppressor_apply(complex<T>* residual, const complex<T>* gains, const suppressor_spectra<T>& s,
                     std::uint32_t& noise, std::size_t bins, const residual_suppressor_numbers<T>& n) noexcept {
        for (std::size_t k = 0; k < bins; ++k) {
            const T e_re = residual[k].re;
            const T e_im = residual[k].im;
            const T g_re = gains[k].re;
            const T g_im = gains[k].im;

            T out_re = g_re * e_re - g_im * e_im;
            T out_im = g_re * e_im + g_im * e_re;

            // The near-end noise floor: two windows' minimum statistics on the smoothed power of
            // E before its gain, and the comfort fill up to it.
            const T p_in = e_re * e_re + e_im * e_im;
            s.floor_power[k] += (T(1) - n.floor_smoothing) * (p_in - s.floor_power[k]);
            if (s.floor_power[k] < s.minimum[k]) {
                s.minimum[k] = s.floor_power[k];
            }
            if (n.comfort_noise) {
                const T fl      = n.floor_bias * (s.minimum[k] < s.previous[k] ? s.minimum[k] : s.previous[k]);
                const T po      = out_re * out_re + out_im * out_im;
                const T deficit = fl - po;
                if (deficit > T(0)) {
                    const T amp = std::sqrt(deficit / T(2));
                    out_re += amp * next_noise<T>(noise);
                    out_im += amp * next_noise<T>(noise);
                }
            }
            residual[k] = {out_re, out_im};
        }
    }

    template <typename T>
    void suppressor_rotate(T* minimum, T* previous, std::size_t bins) noexcept {
        for (std::size_t k = 0; k < bins; ++k) {
            previous[k] = minimum[k];
            minimum[k]  = std::numeric_limits<T>::infinity();
        }
    }

    template <typename T>
    CATENAE_SUPPRESSOR_SCALAR T suppressor_power(const T* x, std::size_t frames, std::size_t stride,
                                                 std::size_t refs) noexcept {
        T power = T(0);
        for (std::size_t r = 0; r < refs; ++r) {
            T s = T(0);
            for (std::size_t i = 0; i < frames; ++i) {
                s += x[i * stride + r] * x[i * stride + r];
            }
            power += s;
        }
        return power;
    }

    template <typename T>
    bool suppressor_receive(T& floor, T power, T ratio) noexcept {
        const T a = power < floor ? T(0.7) : T(0.999);
        floor += (T(1) - a) * (power - floor);
        return power > ratio * floor + T(1e-20);
    }

    template <typename T>
    T suppressor_guard_step(T guard, T target) noexcept {
        return guard + T(0.5) * (target - guard);
    }

#define CATENAE_SUPPRESSOR_INSTANTIATE(T)                                                                              \
    template void suppressor_frames<T>(const T*, const T*, const T*, complex<T>*, complex<T>*, complex<T>*,            \
                                       std::size_t) noexcept;                                                          \
    template T suppressor_estimate<T>(const complex<T>*, const complex<T>*, const suppressor_spectra<T>&, std::size_t, \
                                      const residual_suppressor_numbers<T>&) noexcept;                                 \
    template void suppressor_gain_frame<T>(const T*, complex<T>*, std::size_t) noexcept;                               \
    template void suppressor_taps<T>(const complex<T>*, complex<T>*, std::size_t, std::size_t) noexcept;               \
    template void suppressor_apply<T>(complex<T>*, const complex<T>*, const suppressor_spectra<T>&, std::uint32_t&,    \
                                      std::size_t, const residual_suppressor_numbers<T>&) noexcept;                    \
    template void suppressor_rotate<T>(T*, T*, std::size_t) noexcept;                                                  \
    template T    suppressor_power<T>(const T*, std::size_t, std::size_t, std::size_t) noexcept;                       \
    template bool suppressor_receive<T>(T&, T, T) noexcept;                                                            \
    template T    suppressor_guard_step<T>(T, T) noexcept;

    CATENAE_SUPPRESSOR_INSTANTIATE(float)
    CATENAE_SUPPRESSOR_INSTANTIATE(double)

#undef CATENAE_SUPPRESSOR_INSTANTIATE

} // namespace detail


CATENAE_END_NAMESPACE
