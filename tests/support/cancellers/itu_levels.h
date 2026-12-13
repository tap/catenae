/// @file itu_levels.h
/// @brief The ITU rows' meters: levels in dBov, dBm0 and dBPa, the A-weighting, the 35 ms and
/// sliding meters, P.56's active speech level, and the spectra the double-talk and comfort-noise
/// rows read.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/itu_levels.h and the meters of tests/support/itu_chain.h at
// c6ce7a7 (NOTICE.md), their arithmetic in MuTap's order. The planes are itu_signals.h's: overload
// is |x| = 1, dBov is G.100.1's and dBm0 is A-law's, overload at +3.14 dBm0; dBPa maps through the
// P-series' hands-free alignment, -4.7 dBPa at the mouth reference point to -26 dBov, so
// L_dBov = L_dBPa - 21.3. The spectra are the instruments' own: an unnormalised radix-2 transform
// in double, whose powers are MuTap's transform's to its rounding; no row's input passes through it.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_LEVELS_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_LEVELS_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

#include "cancellers/itu_signals.h"

namespace catenae_test {

    namespace cancellers {

        namespace itu {

            inline constexpr double dbov_per_dbpa = -21.3; ///< L_dBov = L_dBPa + this


            /// The RMS of n samples.
            inline double rms_of(const double* x, std::size_t n) {
                double acc = 0.0;
                for (std::size_t i = 0; i < n; ++i) {
                    acc += x[i] * x[i];
                }
                return std::sqrt(acc / static_cast<double>(n));
            }


            /// The level of n samples in dBov.
            inline double level_dbov(const double* x, std::size_t n) {
                return 20.0 * std::log10(rms_of(x, n));
            }


            /// The RMS of a level in dBPa.
            inline double dbpa_to_rms(double dbpa) {
                return std::pow(10.0, (dbpa + dbov_per_dbpa) / 20.0);
            }


            /// The crest factor of n samples in dB: the peak over the RMS.
            inline double crest_factor_db(const double* x, std::size_t n) {
                double peak = 0.0;
                for (std::size_t i = 0; i < n; ++i) {
                    peak = std::max(peak, std::abs(x[i]));
                }
                return 20.0 * std::log10(peak / rms_of(x, n));
            }


            /// IEC 61672's A-weighting as three bilinear sections, each pole prewarped to its analog
            /// frequency (a pole past 0.45 fs held there, below Nyquist), unity at 1 kHz: four zeros
            /// at s = 0, double poles at 20.598997 and 12194.217 Hz, single at 107.65265 and 737.86223.
            class a_weighting {
              public:
                explicit a_weighting(double fs) {
                    const double w1   = 2.0 * pi * 20.598997;
                    const double w2   = 2.0 * pi * 107.65265;
                    const double w3   = 2.0 * pi * 737.86223;
                    const double w4   = 2.0 * pi * 12194.217;
                    const auto   pole = [fs](double w) {
                        const double wc = std::min(w, 2.0 * pi * 0.45 * fs);
                        const double kw = wc / std::tan(wc / (2.0 * fs));
                        return std::pair<double, double>{kw + w, w - kw};
                    };
                    const std::pair<double, double> p1 = pole(w1);
                    const std::pair<double, double> p2 = pole(w2);
                    const std::pair<double, double> p3 = pole(w3);
                    const std::pair<double, double> p4 = pole(w4);
                    m_sections[0]                      = {
                        1.0, -2.0, 1.0, p1.first * p1.first, 2.0 * p1.first * p1.second, p1.second * p1.second};
                    m_sections[1] = {
                        1.0, -2.0, 1.0, p4.first * p4.first, 2.0 * p4.first * p4.second, p4.second * p4.second};
                    m_sections[2] = {1.0,
                                     2.0,
                                     1.0,
                                     p2.first * p3.first,
                                     p2.first * p3.second + p2.second * p3.first,
                                     p2.second * p3.second};
                    m_gain        = 1.0;
                    m_gain        = 1.0 / magnitude_at(1000.0, fs);
                }

                /// x weighted, from rest.
                std::vector<double> apply(const std::vector<double>& x) const {
                    std::vector<double> y = x;
                    for (const section& s : m_sections) {
                        double x1 = 0.0;
                        double x2 = 0.0;
                        double y1 = 0.0;
                        double y2 = 0.0;
                        for (double& v : y) {
                            const double in  = v;
                            const double out = (s.b0 * in + s.b1 * x1 + s.b2 * x2 - s.a1 * y1 - s.a2 * y2) / s.a0;
                            x2               = x1;
                            x1               = in;
                            y2               = y1;
                            y1               = out;
                            v                = out;
                        }
                    }
                    for (double& v : y) {
                        v *= m_gain;
                    }
                    return y;
                }

                /// The magnitude at f.
                double magnitude_at(double f, double fs) const {
                    const double w  = 2.0 * pi * f / fs;
                    const double c1 = std::cos(w);
                    const double s1 = std::sin(w);
                    const double c2 = std::cos(2.0 * w);
                    const double s2 = std::sin(2.0 * w);
                    double       re = 1.0;
                    double       im = 0.0;
                    for (const section& s : m_sections) {
                        const double nre = s.b0 + s.b1 * c1 + s.b2 * c2;
                        const double nim = -s.b1 * s1 - s.b2 * s2;
                        const double dre = s.a0 + s.a1 * c1 + s.a2 * c2;
                        const double dim = -s.a1 * s1 - s.a2 * s2;
                        const double den = dre * dre + dim * dim;
                        const double hre = (nre * dre + nim * dim) / den;
                        const double him = (nim * dre - nre * dim) / den;
                        const double ore = re * hre - im * him;
                        const double oim = re * him + im * hre;
                        re               = ore;
                        im               = oim;
                    }
                    return std::hypot(re, im) * m_gain;
                }

                /// x's A-weighted level in dBm0(A).
                double level_dbm0a(const std::vector<double>& x) const {
                    const std::vector<double> y = apply(x);
                    return rms_to_dbm0(rms_of(y.data(), y.size()));
                }

              private:
                struct section {
                    double b0, b1, b2, a0, a1, a2;
                };
                section m_sections[3]{};
                double  m_gain = 1.0;
            };


            /// The peak of a sliding window's RMS in dBm0, G.168's rectangular 35 ms.
            inline double peak_windowed_rms_dbm0(const std::vector<double>& x, double fs,
                                                 double window_seconds = 0.035) {
                const auto n   = static_cast<std::size_t>(fs * window_seconds);
                double     acc = 0.0;
                for (std::size_t i = 0; i < n; ++i) {
                    acc += x[i] * x[i];
                }
                double best = acc;
                for (std::size_t i = n; i < x.size(); ++i) {
                    acc += x[i] * x[i] - x[i - n] * x[i - n];
                    best = std::max(best, acc);
                }
                return rms_to_dbm0(std::sqrt(std::max(best, 1e-30) / static_cast<double>(n)));
            }


            /// P.56's active speech level in dBm0: a 30 ms envelope of two one-poles, a hangover of
            /// 200 ms, and the threshold, scanned down from the envelope's peak in 0.5 dB steps, where
            /// the active level first stands 15.9 dB above it. The activity is written where asked.
            inline double active_speech_level_dbm0(const std::vector<double>& x, double fs,
                                                   double* activity = nullptr) {
                const double        g = std::exp(-1.0 / (fs * 0.03));
                std::vector<double> env(x.size());
                double              p        = 0.0;
                double              q        = 0.0;
                double              env_peak = 0.0;
                double              sq       = 0.0;
                for (std::size_t i = 0; i < x.size(); ++i) {
                    sq += x[i] * x[i];
                    p        = g * p + (1.0 - g) * std::abs(x[i]);
                    q        = g * q + (1.0 - g) * p;
                    env[i]   = q;
                    env_peak = std::max(env_peak, q);
                }
                const auto   hangover   = static_cast<std::size_t>(fs * 0.2);
                const double margin_db  = 15.9;
                double       best_level = rms_to_dbm0(std::sqrt(sq / static_cast<double>(x.size())));
                double       best_act   = 1.0;
                for (double thr_db = 20.0 * std::log10(env_peak); thr_db > 20.0 * std::log10(env_peak) - 60.0;
                     thr_db -= 0.5) {
                    const double thr    = std::pow(10.0, thr_db / 20.0);
                    std::size_t  active = 0;
                    std::size_t  hang   = 0;
                    for (const double e : env) {
                        if (e >= thr) {
                            hang = hangover;
                        }
                        if (hang > 0) {
                            ++active;
                            --hang;
                        }
                    }
                    if (active == 0) {
                        continue;
                    }
                    const double level_db = 20.0 * std::log10(std::sqrt(sq / static_cast<double>(active)));
                    if (level_db - thr_db >= margin_db) {
                        best_level = level_db - dbov_per_dbm0;
                        best_act   = static_cast<double>(active) / static_cast<double>(env.size());
                        break;
                    }
                }
                if (activity != nullptr) {
                    *activity = best_act;
                }
                return best_level;
            }


            /// The power of bins 0 to n / 2 of x's transform, unnormalised, x cut or padded with
            /// zeros to n, a power of two: an iterative radix-2 transform over twiddles each computed
            /// from its own angle.
            inline std::vector<double> power_spectrum(const std::vector<double>& x, std::size_t n) {
                std::vector<double> re(n, 0.0);
                std::vector<double> im(n, 0.0);
                std::copy(x.begin(), x.begin() + static_cast<std::ptrdiff_t>(std::min(x.size(), n)), re.begin());
                for (std::size_t i = 1, j = 0; i < n; ++i) {
                    std::size_t bit = n >> 1u;
                    for (; (j & bit) != 0; bit >>= 1u) {
                        j ^= bit;
                    }
                    j ^= bit;
                    if (i < j) {
                        std::swap(re[i], re[j]);
                    }
                }
                std::vector<double> wr(n / 2);
                std::vector<double> wi(n / 2);
                for (std::size_t k = 0; k < n / 2; ++k) {
                    const double a = -2.0 * pi * static_cast<double>(k) / static_cast<double>(n);
                    wr[k]          = std::cos(a);
                    wi[k]          = std::sin(a);
                }
                for (std::size_t len = 2; len <= n; len <<= 1u) {
                    const std::size_t half   = len / 2;
                    const std::size_t stride = n / len;
                    for (std::size_t i = 0; i < n; i += len) {
                        for (std::size_t j = 0; j < half; ++j) {
                            const std::size_t a  = i + j;
                            const std::size_t b  = a + half;
                            const double      cr = wr[j * stride];
                            const double      ci = wi[j * stride];
                            const double      vr = re[b] * cr - im[b] * ci;
                            const double      vi = re[b] * ci + im[b] * cr;
                            re[b]                = re[a] - vr;
                            im[b]                = im[a] - vi;
                            re[a] += vr;
                            im[a] += vi;
                        }
                    }
                }
                std::vector<double> p(n / 2 + 1);
                for (std::size_t k = 0; k <= n / 2; ++k) {
                    p[k] = re[k] * re[k] + im[k] * im[k];
                }
                return p;
            }


            /// The level in dB of x's energy in a plan's combs, f0 +- (df + guard), by one transform
            /// of x under a Hann window, padded to a power of two: the analysis half of P.501
            /// 7.2.4.1, whose comb edges are f0 +- df (a guard of 0).
            inline double comb_band_level_db(const std::vector<double>& x, const amfm_plan& plan, double guard_hz = 0.0,
                                             double fs = css_rate) {
                std::size_t n_fft = 1;
                while (n_fft < x.size()) {
                    n_fft *= 2;
                }
                std::vector<double> w(x.size());
                for (std::size_t i = 0; i < x.size(); ++i) {
                    w[i] = x[i] * symmetric_hann(i, x.size());
                }
                const std::vector<double> p      = power_spectrum(w, n_fft);
                const double              df_bin = fs / static_cast<double>(n_fft);
                double                    acc    = 0.0;
                for (std::size_t c = 0; c < plan.f0.size(); ++c) {
                    const auto k0 = static_cast<std::size_t>((plan.f0[c] - plan.df[c] - guard_hz) / df_bin);
                    const auto k1 = static_cast<std::size_t>((plan.f0[c] + plan.df[c] + guard_hz) / df_bin) + 1;
                    for (std::size_t k = std::max<std::size_t>(1, k0); k <= std::min(n_fft / 2 - 1, k1); ++k) {
                        acc += p[k];
                    }
                }
                return 10.0 * std::log10(std::max(acc, 1e-30));
            }


            /// Welch's power spectral density in dB, bins 0 to n / 2: Hann segments of n, a power of
            /// two, overlapped by half.
            inline std::vector<double> welch_psd_db(const std::vector<double>& x, std::size_t n) {
                std::vector<double> psd(n / 2 + 1, 0.0);
                std::vector<double> win(n);
                for (std::size_t i = 0; i < n; ++i) {
                    win[i] = symmetric_hann(i, n);
                }
                std::vector<double> buf(n);
                std::size_t         segments = 0;
                for (std::size_t off = 0; off + n <= x.size(); off += n / 2, ++segments) {
                    for (std::size_t i = 0; i < n; ++i) {
                        buf[i] = win[i] * x[off + i];
                    }
                    const std::vector<double> p = power_spectrum(buf, n);
                    for (std::size_t k = 0; k <= n / 2; ++k) {
                        psd[k] += p[k];
                    }
                }
                for (double& v : psd) {
                    v = 10.0 * std::log10(v / static_cast<double>(segments) + 1e-30);
                }
                return psd;
            }


            /// A mask over frequency, Hz to dB, straight on a log-frequency axis as the
            /// recommendations draw theirs.
            struct freq_mask {
                std::vector<double> f;
                std::vector<double> db;

                double at(double hz) const {
                    if (hz <= f.front()) {
                        return db.front();
                    }
                    if (hz >= f.back()) {
                        return db.back();
                    }
                    for (std::size_t i = 1; i < f.size(); ++i) {
                        if (hz <= f[i]) {
                            const double a =
                                (std::log(hz) - std::log(f[i - 1])) / (std::log(f[i]) - std::log(f[i - 1]));
                            return db[i - 1] + a * (db[i] - db[i - 1]);
                        }
                    }
                    return db.back();
                }
            };


            /// An attenuation spectrum: third-octave bands' centres and their attenuations in dB.
            struct band_atten {
                std::vector<double> f_center;
                std::vector<double> atten_db;
            };


            /// The attenuation from `ref` to `out` in third-octave bands from f0 to f1, each band's
            /// Welch power summed over its bins.
            inline band_atten attenuation_spectrum(const std::vector<double>& ref, const std::vector<double>& out,
                                                   double fs, std::size_t nfft, double f0, double f1) {
                const std::vector<double> pr = welch_psd_db(ref, nfft);
                const std::vector<double> po = welch_psd_db(out, nfft);
                band_atten                r;
                for (double fc = f0; fc <= f1 * 1.0001; fc *= std::pow(2.0, 1.0 / 3.0)) {
                    const double lo = fc / std::pow(2.0, 1.0 / 6.0);
                    const double hi = fc * std::pow(2.0, 1.0 / 6.0);
                    const auto   k0 = static_cast<std::size_t>(lo * static_cast<double>(nfft) / fs);
                    const auto   k1 =
                        std::min(po.size() - 1, static_cast<std::size_t>(hi * static_cast<double>(nfft) / fs));
                    if (k1 <= k0) {
                        continue;
                    }
                    double sr = 0.0;
                    double so = 0.0;
                    for (std::size_t k = k0; k < k1; ++k) {
                        sr += std::pow(10.0, pr[k] / 10.0);
                        so += std::pow(10.0, po[k] / 10.0);
                    }
                    r.f_center.push_back(fc);
                    r.atten_db.push_back(10.0 * std::log10(sr / so));
                }
                return r;
            }


            /// x's A-weighted level, the 35 ms meter's trace (or `tau`'s) in dBm0(A).
            inline std::vector<double> level_trace_dbm0a(const std::vector<double>& x, double fs, double tau = 0.035) {
                const a_weighting aw(fs);
                return exp_level_meter(fs, tau).trace_dbm0(aw.apply(x));
            }


            /// The largest of x's A-weighted 35 ms trace over [from, to), the window held to x, its
            /// first 100 ms skipped as the meter settles; -1e9 for a window no longer than that.
            inline double max_level_dbm0a(const std::vector<double>& x, double fs, std::size_t from, std::size_t to) {
                to   = std::min(to, x.size());
                from = std::min(from, to);
                const std::vector<double> tr =
                    level_trace_dbm0a(std::vector<double>(x.begin() + static_cast<std::ptrdiff_t>(from),
                                                          x.begin() + static_cast<std::ptrdiff_t>(to)),
                                      fs);
                const std::size_t skip = std::min(static_cast<std::size_t>(0.1 * fs), tr.size());
                if (skip == tr.size()) {
                    return -1e9;
                }
                return *std::max_element(tr.begin() + static_cast<std::ptrdiff_t>(skip), tr.end());
            }


            /// The echo return loss by time t between two unweighted 35 ms traces: the best in the
            /// window before t, so that a read does not land in the CSS's pause.
            class erl_reader {
              public:
                erl_reader(const std::vector<double>& mic, const std::vector<double>& out, double fs,
                           double window_s = 0.35)
                : m_fs(fs)
                , m_win(window_s)
                , m_try(exp_level_meter(fs, 0.035).trace_dbm0(mic))
                , m_tre(exp_level_meter(fs, 0.035).trace_dbm0(out)) {}

                double by(double t_s) const {
                    const auto i0   = static_cast<std::size_t>(std::max(0.0, t_s - m_win) * m_fs);
                    const auto i1   = std::min(m_try.size(), static_cast<std::size_t>(t_s * m_fs));
                    double     best = -1e9;
                    for (std::size_t i = i0; i < i1; ++i) {
                        best = std::max(best, m_try[i] - m_tre[i]);
                    }
                    return best;
                }

              private:
                double              m_fs;
                double              m_win;
                std::vector<double> m_try;
                std::vector<double> m_tre;
            };

        } // namespace itu

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_ITU_LEVELS_H
