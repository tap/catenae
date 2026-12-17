/// @file masking.h
/// @brief The battery's masking model: Johnston's noise masking threshold per frame and critical
/// band, and the noise-to-mask ratio of a signal's distortion against it.
//
// Copyright 2026 Timothy Place
//
// J. D. Johnston, "Transform coding of audio signals using perceptual noise criteria", IEEE J.
// Sel. Areas Commun. 6(2):314-323, 1988, section IV-A, step by step: the power spectrum summed
// into Scharf's critical bands (its Table II); spread across them by Schroeder, Atal and Hall's
// function, 15.81 + 7.5 (x + 0.474) - 17.5 sqrt(1 + (x + 0.474)^2) dB at x Bark from the masker
// (J. Acoust. Soc. Am. 66(6):1647-1652, 1979); the tonality a = min(SFM / -60 dB, 1) from the
// spectral flatness; the threshold the spread spectrum less a (14.5 + i) + (1 - a) 5.5 dB in band
// i; renormalized by the spreading's gain over a flat spectrum; and raised to the threshold in
// quiet, set so that a 4 kHz sine of one least significant bit of 16, 2^-15 of full scale, is at
// it. A band's noise-to-mask ratio is its noise energy over that threshold, audible past 0 dB.
//
// Where the paper leaves a choice open, or this instrument makes another, it says so here:
// - a frame is N values, a power of two, hop N / 2, under a periodic Hann window (Johnston's
//   coder windows its 2,048 values at 32 kHz with an overlap of 1/16); its transform is this
//   file's own radix-2, so the figures are the same on every leg whatever FFT the build has;
// - the threshold in quiet is Terhardt's fit (Hearing Research 1:155-182, 1979) where Johnston
//   reads Fletcher's measurements, taken at a band as the mean in dB of the fit at its two edges,
//   as he does, the lowest band's lower edge at 20 Hz and the highest band's upper at Nyquist, and
//   the 4 kHz sine at the threshold of the band that holds it;
// - bins below 20 Hz, DC among them, are in no band: Johnston codes DC apart;
// - the masker is the reference at the test's level, g r with g the frame's least-squares gain of
//   the test on the reference, and the distortion t - g r, as a test against its reference is
//   scored;
// - a frame counts when its masker is within 40 dB of the loudest frame's.

#ifndef CATENAE_TESTS_SUPPORT_CATENAE_TEST_MASKING_H
#define CATENAE_TESTS_SUPPORT_CATENAE_TEST_MASKING_H

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <vector>

namespace catenae_test {

    namespace masking {

        constexpr double pi = 3.14159265358979323846;

        /// Scharf's critical bands as Johnston's Table II gives them: each band's lower edge in Hz,
        /// the 25th open above.
        constexpr std::array<double, 25> band_lower = {
            0.0,    100.0,  200.0,  300.0,  400.0,  510.0,  630.0,  770.0,  920.0,  1080.0, 1270.0,  1480.0, 1720.0,
            2000.0, 2320.0, 2700.0, 3150.0, 3700.0, 4400.0, 5300.0, 6400.0, 7700.0, 9500.0, 12000.0, 15500.0};


        /// Schroeder, Atal and Hall's spreading function in dB at x Bark from the masker, x the
        /// masked band less the masker's.
        inline double spreading_db(double x) {
            return 15.81 + 7.5 * (x + 0.474) - 17.5 * std::sqrt(1.0 + (x + 0.474) * (x + 0.474));
        }


        /// Terhardt's threshold in quiet in dB SPL at f Hz.
        inline double quiet_db(double f) {
            const double k = f / 1000.0;
            return 3.64 * std::pow(k, -0.8) - 6.5 * std::exp(-0.6 * (k - 3.3) * (k - 3.3)) + 1e-3 * k * k * k * k;
        }


        /// x in place, its length a power of two: the forward transform, the exp(-i) sum.
        inline void transform(std::vector<std::complex<double>>& x) {
            const std::size_t n = x.size();
            for (std::size_t i = 1, j = 0; i < n; ++i) {
                std::size_t bit = n >> 1u;
                for (; (j & bit) != 0; bit >>= 1u) {
                    j ^= bit;
                }
                j ^= bit;
                if (i < j) {
                    std::swap(x[i], x[j]);
                }
            }
            for (std::size_t len = 2; len <= n; len <<= 1u) {
                const double angle = -2.0 * pi / static_cast<double>(len);
                for (std::size_t i = 0; i < n; i += len) {
                    for (std::size_t k = 0; k < len / 2; ++k) {
                        const std::complex<double> w(std::cos(angle * static_cast<double>(k)),
                                                     std::sin(angle * static_cast<double>(k)));
                        const std::complex<double> u = x[i + k];
                        const std::complex<double> v = x[i + k + len / 2] * w;
                        x[i + k]                     = u + v;
                        x[i + k + len / 2]           = u - v;
                    }
                }
            }
        }


        /// The analysis at one rate and frame: the bands present, each bin's band, the spreading,
        /// its gain over a flat spectrum and the threshold in quiet in units of a band's energy.
        class analysis {
          public:
            analysis(double rate, std::size_t n)
            : m_n(n)
            , m_window(n)
            , m_band(n / 2 + 1, -1) {
                for (std::size_t i = 0; i < n; ++i) {
                    m_window[i] = 0.5 - 0.5 * std::cos(2.0 * pi * static_cast<double>(i) / static_cast<double>(n));
                }
                const double nyquist = 0.5 * rate;
                while (m_bands < band_lower.size() && band_lower[m_bands] < nyquist) {
                    ++m_bands;
                }
                for (std::size_t k = 1; k <= n / 2; ++k) {
                    const double f = static_cast<double>(k) * rate / static_cast<double>(n);
                    if (f < 20.0) {
                        continue;
                    }
                    int b = 0;
                    while (static_cast<std::size_t>(b + 1) < m_bands
                           && band_lower[static_cast<std::size_t>(b + 1)] <= f) {
                        ++b;
                    }
                    m_band[k] = b;
                }
                m_spread.assign(m_bands * m_bands, 0.0);
                m_gain.assign(m_bands, 0.0);
                for (std::size_t i = 0; i < m_bands; ++i) {
                    for (std::size_t j = 0; j < m_bands; ++j) {
                        const double s =
                            std::pow(10.0, spreading_db(static_cast<double>(i) - static_cast<double>(j)) / 10.0);
                        m_spread[i * m_bands + j] = s;
                        m_gain[i] += s;
                    }
                }
                // The threshold in quiet: a 4 kHz sine of 2^-15 at it, the other bands by the fit.
                std::vector<double> sine(n);
                for (std::size_t i = 0; i < n; ++i) {
                    sine[i] = std::ldexp(1.0, -15) * std::sin(2.0 * pi * 4000.0 * static_cast<double>(i) / rate);
                }
                const std::vector<double> e   = band_energy(sine);
                double                    ref = 0.0;
                for (const double v : e) {
                    ref += v;
                }
                std::vector<double> db(m_bands, 0.0);
                std::size_t         at_4k = 0;
                for (std::size_t i = 0; i < m_bands; ++i) {
                    const double lo = i == 0 ? 20.0 : band_lower[i];
                    const double hi = i + 1 < m_bands ? band_lower[i + 1] : nyquist;
                    db[i]           = 0.5 * (quiet_db(lo) + quiet_db(hi));
                    at_4k           = lo <= 4000.0 && 4000.0 < hi ? i : at_4k;
                }
                m_quiet.assign(m_bands, 0.0);
                for (std::size_t i = 0; i < m_bands; ++i) {
                    m_quiet[i] = ref * std::pow(10.0, (db[i] - db[at_4k]) / 10.0);
                }
            }

            std::size_t frame() const noexcept {
                return m_n;
            }

            std::size_t bands() const noexcept {
                return m_bands;
            }

            /// x's power windowed and summed into each band present.
            std::vector<double> band_energy(const std::vector<double>& x) const {
                std::vector<double> p = power(x);
                std::vector<double> e(m_bands, 0.0);
                for (std::size_t k = 1; k < p.size(); ++k) {
                    if (m_band[k] >= 0) {
                        e[static_cast<std::size_t>(m_band[k])] += p[k];
                    }
                }
                return e;
            }

            /// The masking threshold of a masker frame in each band, its energy's units.
            std::vector<double> threshold(const std::vector<double>& masker) const {
                const std::vector<double> p = power(masker);
                std::vector<double>       b(m_bands, 0.0);
                double                    log_sum = 0.0;
                double                    sum     = 0.0;
                std::size_t               counted = 0;
                for (std::size_t k = 1; k < p.size(); ++k) {
                    if (m_band[k] < 0) {
                        continue;
                    }
                    b[static_cast<std::size_t>(m_band[k])] += p[k];
                    log_sum += std::log(p[k] + 1e-300);
                    sum += p[k];
                    ++counted;
                }
                const double        am    = sum / static_cast<double>(counted);
                const double        gm    = std::exp(log_sum / static_cast<double>(counted));
                const double        sfm   = 10.0 * std::log10((gm + 1e-300) / (am + 1e-300));
                const double        alpha = std::min(sfm / -60.0, 1.0);
                std::vector<double> t(m_bands, 0.0);
                for (std::size_t i = 0; i < m_bands; ++i) {
                    double c = 0.0;
                    for (std::size_t j = 0; j < m_bands; ++j) {
                        c += m_spread[i * m_bands + j] * b[j];
                    }
                    const double offset = alpha * (14.5 + static_cast<double>(i + 1)) + (1.0 - alpha) * 5.5;
                    const double spread = c * std::pow(10.0, -offset / 10.0);
                    t[i]                = std::max(spread / m_gain[i], m_quiet[i]);
                }
                return t;
            }

          private:
            std::vector<double> power(const std::vector<double>& x) const {
                std::vector<std::complex<double>> f(m_n);
                for (std::size_t i = 0; i < m_n; ++i) {
                    f[i] = std::complex<double>(m_window[i] * x[i], 0.0);
                }
                transform(f);
                std::vector<double> p(m_n / 2 + 1);
                for (std::size_t k = 0; k < p.size(); ++k) {
                    p[k] = std::norm(f[k]);
                }
                return p;
            }

            std::size_t         m_n;
            std::vector<double> m_window;
            std::vector<int>    m_band;
            std::size_t         m_bands = 0;
            std::vector<double> m_spread;
            std::vector<double> m_gain;
            std::vector<double> m_quiet;
        };


        /// What the model found over a signal: the frames counted, those with a band past 0 dB, the
        /// largest ratio of any band and frame and its band (from 1), and the mean over the frames of
        /// each frame's largest.
        struct nmr_result {
            std::size_t frames  = 0;
            std::size_t audible = 0;
            double      largest = -1e300;
            std::size_t band    = 0;
            double      mean    = 0.0;
        };


        /// The noise-to-mask ratio of `test` against `reference`, frame by frame and band by band.
        inline nmr_result nmr(const analysis& a, const std::vector<double>& reference,
                              const std::vector<double>& test) {
            const std::size_t n   = a.frame();
            const std::size_t hop = n / 2;
            struct frame_figures {
                double      energy;
                double      largest;
                std::size_t band;
            };
            std::vector<frame_figures> frames;
            std::vector<double>        masker(n);
            std::vector<double>        noise(n);
            for (std::size_t at = 0; at + n <= std::min(reference.size(), test.size()); at += hop) {
                double rt = 0.0;
                double rr = 0.0;
                for (std::size_t i = 0; i < n; ++i) {
                    rt += reference[at + i] * test[at + i];
                    rr += reference[at + i] * reference[at + i];
                }
                const double g      = rr > 0.0 ? rt / rr : 0.0;
                double       energy = 0.0;
                for (std::size_t i = 0; i < n; ++i) {
                    masker[i] = g * reference[at + i];
                    noise[i]  = test[at + i] - masker[i];
                    energy += masker[i] * masker[i];
                }
                const std::vector<double> t = a.threshold(masker);
                const std::vector<double> e = a.band_energy(noise);
                frame_figures             f{energy, -1e300, 0};
                for (std::size_t i = 0; i < a.bands(); ++i) {
                    const double r = 10.0 * std::log10((e[i] + 1e-300) / t[i]);
                    if (r > f.largest) {
                        f.largest = r;
                        f.band    = i + 1;
                    }
                }
                frames.push_back(f);
            }
            double loudest = 0.0;
            for (const frame_figures& f : frames) {
                loudest = std::max(loudest, f.energy);
            }
            nmr_result res;
            for (const frame_figures& f : frames) {
                if (!(f.energy > loudest * 1e-4)) {
                    continue;
                }
                ++res.frames;
                res.audible += f.largest > 0.0 ? 1 : 0;
                res.mean += f.largest;
                if (f.largest > res.largest) {
                    res.largest = f.largest;
                    res.band    = f.band;
                }
            }
            res.mean /= static_cast<double>(res.frames > 0 ? res.frames : 1);
            return res;
        }

    } // namespace masking

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CATENAE_TEST_MASKING_H
