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
// each spectrum the signals invert is real, so the convention does not enter, and each hop is
// normalised to unit RMS after it, so the scale does not either; the CSS is MuTap's to the last
// bits of the transform.
//
// Levels: digital overload is |x| = 1, dBov is G.100.1's (a full-scale sine reads -3.01 dBov), and
// dBm0 is A-law's plane, overload at +3.14 dBm0. The meter is the one-pole 35 ms integrator of
// G.168's procedures.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_SIGNALS_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_SIGNALS_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "cancellers/portable_random.h"
#include "catenae/fft.h"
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
            /// N samples of the true inverse, 1 / N times the sum. The frame is an array, which the
            /// plan takes beside an array of scratch where the build's engine takes one (vDSP's).
            template <std::size_t N>
            std::vector<double> real_inverse(const std::vector<double>& bins) {
                const auto frame = std::make_unique<std::array<catenae::complex<double>, N / 2 + 1>>();
                for (std::size_t k = 0; k <= N / 2; ++k) {
                    (*frame)[k] = catenae::complex<double>{bins[k], 0.0};
                }
                const int           e     = catenae_test::fft_inverse<double, N>(*frame);
                const double        scale = std::ldexp(1.0, e) / static_cast<double>(N);
                std::vector<double> x(N);
                for (std::size_t n = 0; n < N / 2; ++n) {
                    x[2 * n]     = (*frame)[n].re * scale;
                    x[2 * n + 1] = (*frame)[n].im * scale;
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


            /// Single talk's measurement segment: the PN hop of 8192 points, shaped or not,
            /// cycled to `noise_n` samples (200 ms, 7.2.1.2) at the hop's unit RMS.
            inline std::vector<double> css_pn(std::mt19937& gen, bool shaped, std::size_t noise_n) {
                constexpr std::size_t n_fft = 8192;
                std::vector<double>   bins(n_fft / 2 + 1, 0.0); // DC and Nyquist zero
                for (std::size_t k = 1; k < n_fft / 2; ++k) {
                    bins[k] = bernoulli(gen, 0.5) ? 1.0 : -1.0; // exp(j pi i_k), i_k 0 or 1
                }
                std::vector<double> hop = real_inverse<n_fft>(bins);
                if (shaped) {
                    hop = fir_apply(hop, design_from_corners(css_rate, speech_shaping_corners()));
                }
                double msq = 0.0;
                for (const double v : hop) {
                    msq += v * v;
                }
                const double        mrms = std::sqrt(msq / static_cast<double>(n_fft));
                std::vector<double> meas(noise_n);
                for (std::size_t i = 0; i < noise_n; ++i) {
                    meas[i] = hop[i % n_fft] / mrms;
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
            /// samples (134 times 16), PN 8820 (the 8192-point hop cycled), pause 4471, 350 ms.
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
            /// 3.94e-12 at 16 kHz on a CSS of peak 3.1 (CssByPeriodIsTheStreamConvertedWhole). Built
            /// with CATENAE_TEST_ITU_WHOLE_CSS it converts the stream whole, as MuTap does, so that a
            /// row prints what MuTap's code prints (docs/sketches/cancellers/oracle/itu_rows.sh).
            inline std::vector<double> make_css_at_whole(const css_config& cfg, double fs_out);

            inline std::vector<double> make_css_at(const css_config& cfg, double fs_out) {
#if defined(CATENAE_TEST_ITU_WHOLE_CSS)
                return make_css_at_whole(cfg, fs_out);
#else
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
#endif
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


            /// A linear-phase low-pass of `taps` taps, odd, by a Kaiser-windowed sinc of about 80 dB.
            inline std::vector<double> design_lowpass(double fs, double cutoff_hz, std::size_t taps) {
                std::vector<double> h(taps);
                const double        fc   = cutoff_hz / fs;
                const long          mid  = static_cast<long>(taps / 2);
                const double        beta = 7.857;
                const double        i0b  = bessel_i0(beta);
                for (long i = 0; i < static_cast<long>(taps); ++i) {
                    const long   m = i - mid;
                    const double s =
                        (m == 0) ? 2.0 * fc
                                 : std::sin(2.0 * pi * fc * static_cast<double>(m)) / (pi * static_cast<double>(m));
                    const double r                 = static_cast<double>(m) / static_cast<double>(mid);
                    h[static_cast<std::size_t>(i)] = s * bessel_i0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / i0b;
                }
                return h;
            }


            /// P.501 Figure 7-11: the narrow-band CSS's band limit and shaping, 200 Hz to 3.6 kHz.
            inline std::vector<std::pair<double, double>> narrowband_shaping_corners() {
                return {{50.0, -25.8}, {100.0, -12.8}, {200.0, 17.4},  {215.0, 17.8},   {500.0, 12.2},
                        {1000.0, 7.2}, {2850.0, 0.0},  {3600.0, -2.0}, {3660.0, -20.0}, {3680.0, -30.0}};
            }


            /// P.501 Table 7-7's bandwidths.
            enum class bandwidth { narrowband, wideband, super_wideband, fullband };


            /// x limited to a bandwidth by a low-pass of 1023 taps: 3.6, 7.2 and 14.4 kHz at -3 dB
            /// and deep by 4, 8 and 16 kHz; fullband, or an edge at or past Nyquist, is x.
            inline std::vector<double> band_limit(const std::vector<double>& x, bandwidth bw, double fs = css_rate) {
                double cutoff = 0.0;
                switch (bw) {
                case bandwidth::narrowband:
                    cutoff = 3800.0;
                    break;
                case bandwidth::wideband:
                    cutoff = 7600.0;
                    break;
                case bandwidth::super_wideband:
                    cutoff = 15200.0;
                    break;
                case bandwidth::fullband:
                    return x;
                }
                if (cutoff >= fs / 2.0) {
                    return x;
                }
                return fir_apply(x, design_lowpass(fs, cutoff, 1023));
            }


            /// One channel of P.501 7.2.4's AM-FM multi-sine: each component f0 swept by df at 1 Hz.
            /// The two channels' plans (Table 7-6, wideband) interleave and never overlap within
            /// f0 +- df, which is what the double-talk rows' comb analysis stands on.
            struct amfm_plan {
                std::vector<double> f0;
                std::vector<double> df;
            };


            /// The send channel's plan.
            inline amfm_plan amfm_send_plan() {
                amfm_plan    p;
                const double base[] = {125, 250, 500, 750, 1000, 1250, 1500, 1750};
                const double dev[]  = {2.5, 5, 10, 15, 20, 25, 30, 35};
                for (std::size_t i = 0; i < 8; ++i) {
                    p.f0.push_back(base[i]);
                    p.df.push_back(dev[i]);
                }
                for (double f = 2000.0; f <= 7000.0; f += 250.0) {
                    p.f0.push_back(f);
                    p.df.push_back(40.0);
                }
                return p;
            }


            /// The receive channel's plan.
            inline amfm_plan amfm_receive_plan() {
                amfm_plan    p;
                const double base[] = {180, 270, 540, 810, 1080, 1350, 1620, 1890};
                const double dev[]  = {2.5, 5, 10, 15, 20, 25, 30, 35};
                for (std::size_t i = 0; i < 8; ++i) {
                    p.f0.push_back(base[i]);
                    p.df.push_back(dev[i]);
                }
                for (double f = 2160.0; f <= 6900.0; f += 250.0) {
                    p.f0.push_back(f);
                    p.df.push_back(35.0);
                }
                return p;
            }


            /// `samples` of a plan's signal: [1 + (2/3) cos(2 pi 3 t)] times the sum of its components
            /// A(n) cos(2 pi f0(n) t + df(n) sin(2 pi t)), A falling 5 dB an octave above 250 Hz.
            inline std::vector<double> make_amfm(const amfm_plan& plan, std::size_t samples, double fs = css_rate) {
                std::vector<double> out(samples, 0.0);
                for (std::size_t c = 0; c < plan.f0.size(); ++c) {
                    const double a =
                        (plan.f0[c] <= 250.0) ? 1.0 : std::pow(10.0, -5.0 * std::log2(plan.f0[c] / 250.0) / 20.0);
                    for (std::size_t n = 0; n < samples; ++n) {
                        const double t = static_cast<double>(n) / fs;
                        out[n] += a * std::cos(2.0 * pi * plan.f0[c] * t + plan.df[c] * std::sin(2.0 * pi * t));
                    }
                }
                const double am_f  = 3.0;
                const double am_mu = 2.0 / 3.0;
                for (std::size_t n = 0; n < samples; ++n) {
                    const double t = static_cast<double>(n) / fs;
                    out[n] *= 1.0 + am_mu * std::cos(2.0 * pi * am_f * t);
                }
                return out;
            }


            /// P.501 7.3.4's activation sequence on the CSS's voiced sound: `steps` tokens of 500 ms,
            /// each followed by as long a pause, rising 1 dB a token from `start_gain_db`. Each
            /// token's first sample is pushed onto `token_starts` where one is given.
            inline std::vector<double> make_activation_sequence(std::size_t steps, double start_gain_db,
                                                                std::vector<std::size_t>* token_starts = nullptr,
                                                                double                    fs           = css_rate) {
                const auto          token_n = static_cast<std::size_t>(0.5 * css_rate);
                std::vector<double> token(token_n);
                double              sq = 0.0;
                for (std::size_t i = 0; i < token_n; ++i) {
                    token[i] = static_cast<double>(css_voiced_st[i % 134]) / 32768.0;
                    sq += token[i] * token[i];
                }
                const double rms = std::sqrt(sq / static_cast<double>(token_n));
                for (double& v : token) {
                    v /= rms;
                }
                if (fs < css_rate || fs > css_rate) {
                    token = resample(token, css_rate, fs, static_cast<std::size_t>(0.5 * fs));
                }
                const std::size_t   tok_n = token.size();
                const std::size_t   pau_n = tok_n;
                std::vector<double> out;
                out.reserve((tok_n + pau_n) * steps);
                for (std::size_t s = 0; s < steps; ++s) {
                    const double g = std::pow(10.0, (start_gain_db + static_cast<double>(s)) / 20.0);
                    if (token_starts != nullptr) {
                        token_starts->push_back(out.size());
                    }
                    for (const double v : token) {
                        out.push_back(g * v);
                    }
                    out.insert(out.end(), pau_n, 0.0);
                }
                return out;
            }


            /// Hoth's room noise: white noise shaped by Hoth's density at its corners.
            inline std::vector<double> make_hoth_noise(std::size_t samples, unsigned seed, double fs = css_rate) {
                const std::vector<std::pair<double, double>> corners = {
                    {100.0, 0.0},    {200.0, -1.7},   {400.0, -5.7},   {800.0, -12.4},
                    {1000.0, -14.7}, {2000.0, -22.6}, {4000.0, -30.5}, {8000.0, -39.0}};
                std::mt19937        gen(seed);
                normal<double>      dist(0.0, 1.0);
                std::vector<double> x(samples);
                for (double& v : x) {
                    v = dist(gen);
                }
                return fir_apply(x, design_from_corners(fs, corners));
            }


            /// A stand-in for driving noise, stated as one where it is read (the automotive
            /// recommendations use a vehicle's recordings): flat to 120 Hz, falling 12 dB an octave
            /// past it with a mild shelf, its level wandering +- 2 dB at 0.13 Hz.
            inline std::vector<double> make_driving_noise(std::size_t samples, unsigned seed, double fs = css_rate) {
                const std::vector<std::pair<double, double>> corners = {
                    {50.0, 0.0},     {120.0, 0.0},    {240.0, -12.0},  {480.0, -22.0},
                    {1000.0, -30.0}, {4000.0, -42.0}, {12000.0, -54.0}};
                std::mt19937        gen(seed);
                normal<double>      dist(0.0, 1.0);
                std::vector<double> x(samples);
                for (double& v : x) {
                    v = dist(gen);
                }
                std::vector<double> y = fir_apply(x, design_from_corners(fs, corners));
                for (std::size_t n = 0; n < y.size(); ++n) {
                    const double t = static_cast<double>(n) / fs;
                    y[n] *= std::pow(10.0, 2.0 * std::sin(2.0 * pi * 0.13 * t) / 20.0);
                }
                return y;
            }


            /// P.1110 and P.1120 11.11.6's rotating reflector: a room's path and one early reflection
            /// whose delay sweeps sinusoidally and whose gain follows the rotation, its fractional
            /// delay two taps linearly weighted. The caller fills the path at each hop's time.
            struct moving_reflector {
                std::vector<double> base;               ///< the room's path
                double              tap_gain = 0.1;     ///< the reflection against a unit-energy path
                double              delay0_s = 0.004;   ///< its mean delay
                double              sweep_s  = 0.0008;  ///< the sweep's amplitude, about 27 cm
                double              rate_hz  = 0.25;    ///< the rotation, 15 rpm
                double              fs       = 48000.0; ///< the path's rate

                void fill(double t_seconds, std::vector<double>& path) const {
                    path.assign(base.begin(), base.end());
                    const double d  = delay0_s + sweep_s * std::sin(2.0 * pi * rate_hz * t_seconds);
                    const double g  = tap_gain * std::abs(std::cos(2.0 * pi * rate_hz * t_seconds));
                    const double ds = d * fs;
                    const auto   i0 = static_cast<std::size_t>(ds);
                    const double fr = ds - static_cast<double>(i0);
                    if (i0 + 1 < path.size()) {
                        path[i0] += g * (1.0 - fr);
                        path[i0 + 1] += g * fr;
                    }
                }
            };

        } // namespace itu

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_SIGNALS_H
