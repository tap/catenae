/// @file itu_signals.h
/// @brief ITU-T P.501's composite source signal, generated from the recommendation's description,
/// its rate converter and its level in dBm0: the far end of the cancellers' G.168 rows.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/itu_signals.h, itu_levels.h and window.h at c6ce7a7
// (NOTICE.md), the parts the open-loop rows use, their arithmetic in MuTap's order. Generated from
// P.501 (04/2025), no ITU signal file redistributed. The CSS lives at 44.1 kHz, where its framing
// is sample-exact (350 ms = 15435 samples), and reaches 48 and 16 kHz through the converter of
// 7.2.1.2 NOTE 2 (windowed sinc, Kaiser, about 80 dB), its period still sample-exact (16800 and
// 5600 samples). The voiced segments are the literal tables 7-1 and 7-2; the PN segment is
// compliant by construction (flat magnitude, random 0 or pi phases from a fixed mt19937 seed, the
// 8192-point variant of 7.2.1.3), not ITU's reference file. MuTap's transform is catenae's here:
// each spectrum the signals invert is real, so the convention does not enter, and each block is
// normalised to unit RMS after it, so the scale does not either; the CSS is MuTap's to the last
// bits of the transform.
//
// Levels: digital overload is |x| = 1, dBov is G.100.1's (a full-scale sine reads -3.01 dBov), and
// dBm0 is A-law's plane, overload at +3.14 dBm0. The meter is the one-pole 35 ms integrator of
// G.168's procedures.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_SIGNALS_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_SIGNALS_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>
#include <utility>
#include <vector>

#include "cancellers/portable_random.h"
#include "catenae/fft.h"
#include "catenae/span.h"
#include "catenae_test/fft_engines.h"

namespace catenae_test {

    namespace cancellers {

        namespace itu {

            inline constexpr double pi       = 3.14159265358979323846;
            inline constexpr double css_rate = 44100.0; ///< the CSS's own rate

            /// P.501 Table 7-1: the single-talk voiced segment, 3.04 ms at 44.1 kHz, repeated 16
            /// times; 16-bit sample values.
            inline constexpr int css_voiced_st[134] = {
                -76,   112,   298,   472,   628,   776,   916,   1068,  1234,  1398,  1572,  1752,  1932,  2098,  2244,
                2360,  2456,  2538,  2626,  2730,  2824,  2904,  2964,  2996,  3032,  3072,  3116,  3158,  3180,  3180,
                3168,  3146,  3132,  3122,  3108,  3096,  3076,  3038,  2992,  2930,  2866,  2808,  2764,  2728,  2686,
                2632,  2572,  2496,  2432,  2382,  2362,  2368,  2392,  2410,  2430,  2444,  2460,  2472,  2452,  2398,
                2300,  2178,  2068,  1976,  1892,  1824,  1772,  1742,  1750,  1760,  1762,  1736,  1684,  1624,  1572,
                1516,  1460,  1390,  1306,  1170,  968,   702,   394,   76,    -244,  -594,  -968,  -1384, -1846, -2356,
                -2898, -3462, -4024, -4590, -5154, -5716, -6298, -6912, -7556, -8194, -8719, -8998, -8898, -8378, -7492,
                -6414, -5334, -4428, -3772, -3360, -3128, -3002, -2924, -2870, -2830, -2800, -2792, -2806, -2844, -2888,
                -2898, -2846, -2698, -2460, -2166, -1846, -1544, -1274, -1032, -818,  -626,  -456,  -298,  -130};

            /// P.501 Table 7-2: the double-talk voiced segment, 5.19 ms at 44.1 kHz, repeated 14
            /// times, at another pitch so that the two stay decorrelated.
            inline constexpr int css_voiced_dt[229] = {
                -64,   148,   341,   502,   637,   750,   856,   973,   1095,  1230,  1380,  1486,  1591,  1681,  1763,
                1844,  1927,  2014,  2097,  2170,  2242,  2310,  2364,  2413,  2450,  2474,  2485,  2474,  2446,  2408,
                2363,  2322,  2287,  2243,  2185,  2109,  2009,  1906,  1806,  1709,  1614,  1515,  1416,  1316,  1212,
                1118,  1023,  935,   852,   762,   686,   615,   540,   477,   416,   364,   316,   271,   231,   197,
                166,   139,   121,   104,   96,    88,    88,    96,    97,    109,   124,   139,   158,   178,   206,
                227,   255,   291,   323,   357,   391,   429,   462,   500,   534,   568,   606,   640,   676,   706,
                735,   762,   789,   814,   835,   856,   875,   890,   905,   911,   926,   930,   935,   939,   935,
                940,   935,   926,   925,   911,   901,   887,   875,   857,   845,   826,   812,   789,   766,   751,
                727,   709,   690,   660,   645,   626,   604,   588,   571,   555,   538,   513,   500,   483,   470,
                456,   441,   428,   419,   409,   406,   397,   388,   386,   379,   377,   377,   368,   367,   413,
                422,   413,   422,   426,   429,   432,   443,   456,   479,   512,   561,   618,   686,   770,   856,
                959,   1073,  1190,  1319,  1458,  1598,  1749,  1894,  2039,  2179,  2310,  2413,  2477,  2488,  2461,
                2395,  2299,  2174,  2033,  1864,  1663,  1439,  1188,  905,   588,   255,   -73,   -457,  -852,  -1263,
                -1693, -2153, -2643, -3152, -3687, -4239, -4797, -5381, -5974, -6571, -7170, -7779, -8382, -8968, -9478,
                -9826, -9925, -9752, -9318, -8667, -7903, -7087, -6287, -5541, -4849, -4202, -3601, -3033, -2506, -2015,
                -1553, -1120, -726,  -364};

            /// The symmetric Hann window's sample i of n, in double, left to right, as MuTap's.
            inline double symmetric_hann(std::size_t i, std::size_t n) noexcept {
                return 0.5 - 0.5 * std::cos(2.0 * pi * static_cast<double>(i) / static_cast<double>(n - 1));
            }


            /// The zeroth-order modified Bessel function by its series, 31 terms.
            inline double bessel_i0(double v) noexcept {
                double sum  = 1.0;
                double term = 1.0;
                for (int i = 1; i < 32; ++i) {
                    term *= (v / (2.0 * i)) * (v / (2.0 * i));
                    sum += term;
                }
                return sum;
            }


            /// The inverse of a real spectrum of N / 2 + 1 bins, each bin's value given in `bins`:
            /// N samples of the true inverse, 1 / N times the sum.
            template <std::size_t N>
            std::vector<double> real_inverse(const std::vector<double>& bins) {
                std::vector<catenae::complex<double>> frame(N / 2 + 1);
                for (std::size_t k = 0; k <= N / 2; ++k) {
                    frame[k] = catenae::complex<double>{bins[k], 0.0};
                }
                catenae::span<catenae::complex<double>, N / 2 + 1> view(frame.data(), frame.size());
                const int                                          e     = catenae_test::fft_inverse<double, N>(view);
                const double                                       scale = std::ldexp(1.0, e) / static_cast<double>(N);
                std::vector<double>                                x(N);
                for (std::size_t n = 0; n < N / 2; ++n) {
                    x[2 * n]     = frame[n].re * scale;
                    x[2 * n + 1] = frame[n].im * scale;
                }
                return x;
            }


            /// A linear-phase FIR of 2049 taps from a magnitude given at corners, {Hz, dB},
            /// straight in dB over log frequency (P.501's Figures 7-10 and 7-11), by frequency
            /// sampling at 4096 points, its centre half under a Hann window.
            inline std::vector<double> design_from_corners(double                                        fs,
                                                           const std::vector<std::pair<double, double>>& corners) {
                constexpr std::size_t fft_size = 4096;
                const auto            gain_at  = [&](double f) {
                    if (f <= corners.front().first) {
                        return corners.front().second;
                    }
                    if (f >= corners.back().first) {
                        return corners.back().second;
                    }
                    for (std::size_t i = 1; i < corners.size(); ++i) {
                        if (f <= corners[i].first) {
                            const double lf0 = std::log10(corners[i - 1].first);
                            const double lf1 = std::log10(corners[i].first);
                            const double t   = (std::log10(f) - lf0) / (lf1 - lf0);
                            return corners[i - 1].second + t * (corners[i].second - corners[i - 1].second);
                        }
                    }
                    return corners.back().second;
                };
                std::vector<double> bins(fft_size / 2 + 1);
                const double        df = fs / static_cast<double>(fft_size);
                bins[0]                = std::pow(10.0, gain_at(1e-3) / 20.0);
                bins[fft_size / 2]     = std::pow(10.0, gain_at(fs / 2.0) / 20.0);
                for (std::size_t k = 1; k < fft_size / 2; ++k) {
                    bins[k] = std::pow(10.0, gain_at(df * static_cast<double>(k)) / 20.0);
                }
                std::vector<double> h = real_inverse<fft_size>(bins);
                std::rotate(h.begin(), h.begin() + static_cast<std::ptrdiff_t>(fft_size / 2), h.end());
                const std::size_t   taps = fft_size / 2 + 1;
                std::vector<double> out(taps);
                for (std::size_t i = 0; i < taps; ++i) {
                    out[i] = h[fft_size / 2 - taps / 2 + i] * symmetric_hann(i, taps);
                }
                return out;
            }


            /// x through a linear-phase FIR h, its delay of half its length taken back.
            inline std::vector<double> fir_apply(const std::vector<double>& x, const std::vector<double>& h) {
                std::vector<double> y(x.size(), 0.0);
                const std::size_t   half = h.size() / 2;
                for (std::size_t n = 0; n < x.size(); ++n) {
                    double acc = 0.0;
                    for (std::size_t k = 0; k < h.size(); ++k) {
                        const long idx = static_cast<long>(n + half) - static_cast<long>(k);
                        if (idx >= 0 && idx < static_cast<long>(x.size())) {
                            acc += h[k] * x[static_cast<std::size_t>(idx)];
                        }
                    }
                    y[n] = acc;
                }
                return y;
            }


            /// P.501 7.2.1.2 NOTE 2's converter, "close to an ideal rectangular filter", stopband
            /// above 60 dB and ripple under 0.2 dB: a Kaiser-windowed sinc of half-width 192
            /// evaluated at each output sample; `out_len` pins the length where the framing asks.
            inline std::vector<double> resample(const std::vector<double>& x, double fs_in, double fs_out,
                                                std::size_t out_len = 0) {
                const double      ratio = fs_out / fs_in;
                const std::size_t n_out =
                    out_len != 0 ? out_len
                                 : static_cast<std::size_t>(std::llround(static_cast<double>(x.size()) * ratio));
                const int           half   = 192;
                const double        cutoff = 0.5 * std::min(1.0, ratio) * 0.985; // cycles per input sample
                const double        beta   = 7.857;                              // about 80 dB
                const double        i0b    = bessel_i0(beta);
                std::vector<double> y(n_out, 0.0);
                for (std::size_t n = 0; n < n_out; ++n) {
                    const double t   = static_cast<double>(n) / ratio;
                    const long   k0  = static_cast<long>(std::floor(t)) - half + 1;
                    double       acc = 0.0;
                    for (long k = k0; k < k0 + 2 * half; ++k) {
                        if (k < 0 || k >= static_cast<long>(x.size())) {
                            continue;
                        }
                        const double u = t - static_cast<double>(k);
                        const double s =
                            !(u < 0.0) && !(u > 0.0) ? 2.0 * cutoff : std::sin(2.0 * pi * cutoff * u) / (pi * u);
                        const double r = u / static_cast<double>(half);
                        if (!(std::abs(r) < 1.0)) {
                            continue;
                        }
                        acc += x[static_cast<std::size_t>(k)] * s * bessel_i0(beta * std::sqrt(1.0 - r * r)) / i0b;
                    }
                    y[n] = acc;
                }
                return y;
            }


            /// P.501 Figure 7-10: the speech shaping of the fullband CSS's PN segment.
            inline std::vector<std::pair<double, double>> speech_shaping_corners() {
                return {{50.0, -0.8},  {100.0, 9.2},   {200.0, 19.6},  {215.0, 18.8},  {500.0, 13.1},  {1000.0, 8.0},
                        {2850.0, 0.4}, {3600.0, -1.3}, {5000.0, -3.5}, {7690.0, -6.6}, {7800.0, -7.8}, {8700.0, -20.0}};
            }


            /// A CSS stream: single talk, or the double-talk variant.
            enum class css_kind { single_talk, double_talk };


            /// What a CSS stream is made of.
            struct css_config {
                css_kind    kind    = css_kind::single_talk;
                std::size_t periods = 4;     ///< periods, their polarity alternating
                bool        shaped  = false; ///< Figure 7-10's shaping on the PN segment
                unsigned    seed    = 501;   ///< the PN's phases, or the double talk's noise
            };


            /// The CSS's voiced segment: `reps` cycles of a table of `tab_n` samples, at unit RMS.
            inline std::vector<double> css_voiced(const int* tab, std::size_t tab_n, std::size_t reps) {
                const std::size_t   voiced_n = tab_n * reps;
                std::vector<double> voiced(voiced_n);
                double              vsq = 0.0;
                for (std::size_t i = 0; i < voiced_n; ++i) {
                    voiced[i] = static_cast<double>(tab[i % tab_n]) / 32768.0;
                    vsq += voiced[i] * voiced[i];
                }
                const double vrms = std::sqrt(vsq / static_cast<double>(voiced_n));
                for (double& v : voiced) {
                    v /= vrms;
                }
                return voiced;
            }


            /// Single talk's measurement segment: the PN block of 8192 points, shaped or not,
            /// cycled to `noise_n` samples (200 ms, 7.2.1.2) at the block's unit RMS.
            inline std::vector<double> css_pn(std::mt19937& gen, bool shaped, std::size_t noise_n) {
                constexpr std::size_t n_fft = 8192;
                std::vector<double>   bins(n_fft / 2 + 1, 0.0); // DC and Nyquist zero
                for (std::size_t k = 1; k < n_fft / 2; ++k) {
                    bins[k] = bernoulli(gen, 0.5) ? 1.0 : -1.0; // exp(j pi i_k), i_k 0 or 1
                }
                std::vector<double> block = real_inverse<n_fft>(bins);
                if (shaped) {
                    block = fir_apply(block, design_from_corners(css_rate, speech_shaping_corners()));
                }
                double msq = 0.0;
                for (const double v : block) {
                    msq += v * v;
                }
                const double        mrms = std::sqrt(msq / static_cast<double>(n_fft));
                std::vector<double> meas(noise_n);
                for (std::size_t i = 0; i < noise_n; ++i) {
                    meas[i] = block[i % n_fft] / mrms;
                }
                return meas;
            }


            /// Double talk's measurement segment: `noise_n` samples of Gaussian noise at unit RMS.
            inline std::vector<double> css_noise(std::mt19937& gen, std::size_t noise_n) {
                std::vector<double> meas(noise_n);
                normal<double>      dist(0.0, 1.0);
                for (double& v : meas) {
                    v = dist(gen);
                }
                double msq = 0.0;
                for (const double v : meas) {
                    msq += v * v;
                }
                const double mrms = std::sqrt(msq / static_cast<double>(noise_n));
                for (double& v : meas) {
                    v /= mrms;
                }
                return meas;
            }


            /// One CSS stream at 44.1 kHz by P.501 7.2.1.2 to 7.2.1.4. Single talk: voiced 2144
            /// samples (134 times 16), PN 8820 (the 8192-point block cycled), pause 4471, 350 ms.
            /// Double talk: voiced 3206 (229 times 14), Gaussian noise 8820, pause 5614, 400 ms.
            /// Its level is set afterwards.
            inline std::vector<double> make_css(const css_config& cfg) {
                const bool                st       = cfg.kind == css_kind::single_talk;
                const std::size_t         noise_n  = 8820;
                const std::size_t         period_n = st ? 15435 : 17640;
                const std::vector<double> voiced =
                    st ? css_voiced(css_voiced_st, 134, 16) : css_voiced(css_voiced_dt, 229, 14);
                const std::size_t         pause_n = period_n - voiced.size() - noise_n;
                std::mt19937              gen(cfg.seed);
                const std::vector<double> meas = st ? css_pn(gen, cfg.shaped, noise_n) : css_noise(gen, noise_n);

                std::vector<double> out;
                out.reserve(period_n * cfg.periods);
                for (std::size_t p = 0; p < cfg.periods; ++p) {
                    const double sign = (p % 2 == 0) ? 1.0 : -1.0; // the polarity inverted each period
                    for (const double v : voiced) {
                        out.push_back(sign * v);
                    }
                    for (const double v : meas) {
                        out.push_back(sign * v);
                    }
                    out.insert(out.end(), pause_n, 0.0);
                }
                return out;
            }


            /// The CSS at 48 or 16 kHz: made at 44.1 kHz, converted, its length the periods' exact
            /// count (16800 a period at 48 kHz, 5600 at 16 kHz; double talk 19200 and 6400). The
            /// converter runs over one period with the head of the next, and over the last period
            /// alone, and the periods are those with their polarity alternating: its kernel reaches
            /// 192 samples, within a period's own pause, at a twentieth of the cost of converting the
            /// stream whole. That differs from the whole only where an output's phase falls on an
            /// input sample: the rounding of the phase then decides whether the kernel's edge tap,
            /// weighted by the window's 1 / I0(beta), is taken, by at most 4.52e-6 at 48 kHz and
            /// 3.94e-12 at 16 kHz on a CSS of peak 3.1 (CssByPeriodIsTheStreamConvertedWhole).
            inline std::vector<double> make_css_at(const css_config& cfg, double fs_out) {
                css_config one                     = cfg;
                one.periods                        = 2;
                const std::vector<double> native   = make_css(one);
                const std::size_t         period_n = native.size() / 2;
                const double              period_s = (cfg.kind == css_kind::single_talk) ? 0.350 : 0.400;
                const auto                n_out    = static_cast<std::size_t>(std::llround(period_s * fs_out));
                const std::vector<double> mid      = resample(
                    std::vector<double>(native.begin(), native.begin() + static_cast<std::ptrdiff_t>(period_n + 256)),
                    css_rate, fs_out, n_out);
                const std::vector<double> last = resample(
                    std::vector<double>(native.begin(), native.begin() + static_cast<std::ptrdiff_t>(period_n)),
                    css_rate, fs_out, n_out);
                std::vector<double> out;
                out.reserve(n_out * cfg.periods);
                for (std::size_t p = 0; p < cfg.periods; ++p) {
                    const double               sign       = (p % 2 == 0) ? 1.0 : -1.0;
                    const std::vector<double>& one_period = (p + 1 < cfg.periods) ? mid : last;
                    for (const double v : one_period) {
                        out.push_back(sign * v);
                    }
                }
                return out;
            }


            /// The CSS converted whole, as MuTap converts it: the reference make_css_at is held to.
            inline std::vector<double> make_css_at_whole(const css_config& cfg, double fs_out) {
                const std::vector<double> native   = make_css(cfg);
                const double              period_s = (cfg.kind == css_kind::single_talk) ? 0.350 : 0.400;
                const auto n_out = static_cast<std::size_t>(std::llround(period_s * fs_out)) * cfg.periods;
                return resample(native, css_rate, fs_out, n_out);
            }


            /// dBov per dBm0: overload is +3.14 dBm0.
            inline constexpr double dbov_per_dbm0 = -3.14;

            /// The RMS of a level in dBm0.
            inline double dbm0_to_rms(double dbm0) {
                return std::pow(10.0, (dbm0 + dbov_per_dbm0) / 20.0);
            }


            /// The level in dBm0 of an RMS.
            inline double rms_to_dbm0(double rms) {
                return 20.0 * std::log10(rms) - dbov_per_dbm0;
            }


            /// x scaled in place to a total RMS in dBm0, pauses included (P.501 7.2.1.1 b).
            inline void set_level_dbm0(std::vector<double>& x, double dbm0) {
                double acc = 0.0;
                for (const double v : x) {
                    acc += v * v;
                }
                const double g = dbm0_to_rms(dbm0) / std::sqrt(acc / static_cast<double>(x.size()));
                for (double& v : x) {
                    v *= g;
                }
            }


            /// The one-pole mean-square meter of G.168's procedures, its trace in dBm0 per sample.
            class exp_level_meter {
              public:
                exp_level_meter(double fs, double tau_seconds)
                : m_alpha(1.0 - std::exp(-1.0 / (fs * tau_seconds))) {}

                std::vector<double> trace_dbm0(const std::vector<double>& x) const {
                    std::vector<double> out(x.size());
                    double              ms = 0.0;
                    for (std::size_t i = 0; i < x.size(); ++i) {
                        ms += m_alpha * (x[i] * x[i] - ms);
                        out[i] = rms_to_dbm0(std::sqrt(std::max(ms, 1e-30)));
                    }
                    return out;
                }

              private:
                double m_alpha;
            };

        } // namespace itu

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_SIGNALS_H
