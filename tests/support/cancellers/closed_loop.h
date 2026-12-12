/// @file closed_loop.h
/// @brief The closed acoustic loop, block by block: a microphone hearing the loudspeaker through a
/// true path, a canceller, and a forward path of a gain and a delay back to the loudspeaker; the
/// near ends the claims are measured on; and the loop's stable gain, measured and bounded.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/closed_loop.h at c6ce7a7 (NOTICE.md), expression for
// expression:
//
//   y(n) = v(n) + F(q) u(n)       the microphone: the near end and the path times the loudspeaker
//   e(n) = y(n) - F_hat(q) u(n)   the canceller's residual (e = y with the loop open)
//   u(n) = clip(K e(n - d))       the forward path: a gain K, a delay d, the loudspeaker's limit
//
// The forward delay is a block at least, so that a block's u comes from residuals already
// computed; the path's convolution runs a frame at a time. A canceller is any type whose
// `process_block(u, y, e)` takes a block in the loop's format, `canceller_dut` among them; a probe
// of the stable gain copies the canceller it is given, its state with it, as MuTap copies one. A
// run is reproducible. The two bounds of the stable gain take the path's spectrum from catenae's
// own transform in double, where MuTap took Ooura's, so their last bits are catenae's.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_CLOSED_LOOP_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_CLOSED_LOOP_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <type_traits>
#include <utility>
#include <vector>

#include "cancellers/loudspeaker_band.h"
#include "cancellers/portable_random.h"
#include "catenae/fft.h"

namespace catenae_test {

    namespace cancellers {

        /// The loop with its loop open: no canceller, the residual the microphone.
        struct open_loop {
            template <typename T>
            void process_block(const T*, const T*, T*) noexcept {}
        };


        /// The closed loop over a true path, in blocks of the canceller's block.
        template <typename Sample>
        class closed_loop_sim {
          public:
            /// The loop: its path, its block, its forward delay and gain, the loudspeaker's limit.
            struct config {
                std::vector<Sample> feedback_path;          ///< F, the true path
                std::size_t         block_size      = 64;   ///< the canceller's block
                std::size_t         forward_delay   = 128;  ///< d, frames, a block at least
                double              forward_gain_db = 0.0;  ///< K
                double              speaker_limit   = 1000; ///< the clip on |u|
            };

            explicit closed_loop_sim(config cfg)
            : m_cfg(std::move(cfg))
            , m_u_work(m_cfg.feedback_path.size() - 1 + m_cfg.block_size)
            , m_e_hist(m_cfg.forward_delay)
            , m_u(m_cfg.block_size)
            , m_y(m_cfg.block_size)
            , m_e(m_cfg.block_size) {
                set_forward_gain_db(m_cfg.forward_gain_db);
            }

            /// The forward gain K, in dB.
            void set_forward_gain_db(double k_db) {
                m_cfg.forward_gain_db = k_db;
                m_gain                = std::pow(10.0, k_db / 20.0);
            }

            /// The block.
            std::size_t block_size() const {
                return m_cfg.block_size;
            }

            /// One block of the near end v through the loop and `canceller`, null for the loop
            /// open. @return the residual's RMS over the block, infinite once it is not finite.
            template <typename Canceller>
            double step(const Sample* v, Canceller* canceller) {
                const std::size_t b   = m_cfg.block_size;
                const std::size_t lf  = m_cfg.feedback_path.size();
                const double      lim = m_cfg.speaker_limit;
                for (std::size_t i = 0; i < b; ++i) {
                    double u = m_gain * static_cast<double>(m_e_hist[i]);
                    if (!(u >= -lim)) { // NaN too
                        u = -lim;
                    }
                    if (u > lim) {
                        u = lim;
                    }
                    m_u[i] = static_cast<Sample>(u);
                }
                for (std::size_t i = 0; i < b; ++i) {
                    m_u_work[lf - 1 + i] = m_u[i];
                }
                for (std::size_t i = 0; i < b; ++i) {
                    double acc = 0.0;
                    for (std::size_t k = 0; k < lf; ++k) {
                        acc +=
                            static_cast<double>(m_cfg.feedback_path[k]) * static_cast<double>(m_u_work[lf - 1 + i - k]);
                    }
                    m_y[i] = static_cast<Sample>(static_cast<double>(v[i]) + acc);
                }
                for (std::size_t i = 0; i + 1 < lf; ++i) {
                    m_u_work[i] = m_u_work[b + i];
                }
                if (canceller != nullptr) {
                    canceller->process_block(m_u.data(), m_y.data(), m_e.data());
                }
                else {
                    for (std::size_t i = 0; i < b; ++i) {
                        m_e[i] = m_y[i];
                    }
                }
                for (std::size_t i = 0; i + b < m_cfg.forward_delay; ++i) {
                    m_e_hist[i] = m_e_hist[i + b];
                }
                for (std::size_t i = 0; i < b; ++i) {
                    m_e_hist[m_cfg.forward_delay - b + i] = m_e[i];
                }
                double rms = 0.0;
                for (std::size_t i = 0; i < b; ++i) {
                    rms += static_cast<double>(m_e[i]) * static_cast<double>(m_e[i]);
                }
                rms = std::sqrt(rms / static_cast<double>(b));
                return std::isfinite(rms) ? rms : std::numeric_limits<double>::infinity();
            }

            /// The last block's residual.
            const std::vector<Sample>& error_block() const {
                return m_e;
            }

            /// The last block's loudspeaker.
            const std::vector<Sample>& speaker_block() const {
                return m_u;
            }

          private:
            config              m_cfg;
            double              m_gain = 1.0;
            std::vector<Sample> m_u_work; ///< u's history and the block, for F's convolution
            std::vector<Sample> m_e_hist; ///< the last d residuals
            std::vector<Sample> m_u;
            std::vector<Sample> m_y;
            std::vector<Sample> m_e;
        };


        // ------------------------------------------------------------------------- the near ends

        /// x times `scale`, in `Sample`: in place where that is `double`, so that a long near end
        /// is held once and not twice (the M55's heap is 2 MB, and 3000 blocks are 1.5 MB).
        template <typename Sample>
        std::vector<Sample> scaled_near_end(std::vector<double> x, double scale) {
            if constexpr (std::is_same<Sample, double>::value) {
                for (double& value : x) {
                    value = value * scale;
                }
                return x;
            }
            else {
                std::vector<Sample> v(x.size());
                for (std::size_t i = 0; i < x.size(); ++i) {
                    v[i] = static_cast<Sample>(x[i] * scale);
                }
                return v;
            }
        }


        /// Gaussian noise of unit variance.
        template <typename Sample>
        std::vector<Sample> white_near_end(std::size_t n, unsigned seed) {
            std::mt19937        gen(seed);
            normal<double>      dist(0.0, 1.0);
            std::vector<Sample> v(n);
            for (Sample& x : v) {
                x = static_cast<Sample>(dist(gen));
            }
            return v;
        }


        /// Three incommensurate sinusoids of unit RMS together, over a noise 40 dB down: the
        /// material that biases a canceller adapting in the loop without prewhitening.
        template <typename Sample>
        std::vector<Sample> tonal_near_end(std::size_t n, unsigned seed) {
            std::mt19937        gen(seed);
            normal<double>      dist(0.0, 1.0);
            std::vector<Sample> v(n);
            const double        amp = std::sqrt(2.0 / 3.0);
            for (std::size_t i = 0; i < n; ++i) {
                const double t = static_cast<double>(i);
                const double s =
                    amp
                        * (std::sin(0.031 * 2.0 * loop_pi * t + 0.1) + std::sin(0.093 * 2.0 * loop_pi * t + 1.3)
                           + std::sin(0.171 * 2.0 * loop_pi * t + 2.9))
                    + 0.01 * dist(gen);
                v[i] = static_cast<Sample>(s);
            }
            return v;
        }


        /// White noise through an all-pole filter of order 4, two resonances, of unit RMS: an
        /// envelope like speech's.
        template <typename Sample>
        std::vector<Sample> ar_near_end(std::size_t n, unsigned seed) {
            std::mt19937        gen(seed);
            normal<double>      dist(0.0, 1.0);
            const double        a1[] = {-2.0 * 0.97 * std::cos(0.03 * 2.0 * loop_pi), 0.97 * 0.97};
            const double        a2[] = {-2.0 * 0.95 * std::cos(0.11 * 2.0 * loop_pi), 0.95 * 0.95};
            std::vector<double> x(n, 0.0);
            double              s1[2]  = {0.0, 0.0};
            double              s2[2]  = {0.0, 0.0};
            double              energy = 0.0;
            for (std::size_t i = 0; i < n; ++i) {
                double w = dist(gen);
                w        = w - a1[0] * s1[0] - a1[1] * s1[1];
                s1[1]    = s1[0];
                s1[0]    = w;
                w        = w - a2[0] * s2[0] - a2[1] * s2[1];
                s2[1]    = s2[0];
                s2[0]    = w;
                x[i]     = w;
                energy += w * w;
            }
            return scaled_near_end<Sample>(std::move(x), std::sqrt(static_cast<double>(n) / energy));
        }


        /// `white_near_end(n, seed)`'s values one at a time, the same bits, for a near end longer
        /// than the M55's heap holds.
        template <typename Sample>
        class white_stream {
          public:
            explicit white_stream(unsigned seed)
            : m_gen(seed) {}

            Sample next() {
                return static_cast<Sample>(m_dist(m_gen));
            }

          private:
            std::mt19937   m_gen;
            normal<double> m_dist{0.0, 1.0};
        };


        /// `ar_near_end(n, seed)`'s values one at a time, the same bits: a first pass over the
        /// draws finds the scale to unit RMS, and the second gives the values.
        template <typename Sample>
        class ar_stream {
          public:
            ar_stream(std::size_t n, unsigned seed)
            : m_seed(seed) {
                restart();
                double energy = 0.0;
                for (std::size_t i = 0; i < n; ++i) {
                    const double w = step();
                    energy += w * w;
                }
                m_scale = std::sqrt(static_cast<double>(n) / energy);
                restart();
            }

            Sample next() {
                return static_cast<Sample>(step() * m_scale);
            }

          private:
            void restart() {
                m_gen.seed(m_seed);
                m_dist  = normal<double>(0.0, 1.0);
                m_s1[0] = 0.0;
                m_s1[1] = 0.0;
                m_s2[0] = 0.0;
                m_s2[1] = 0.0;
            }

            double step() {
                double w = m_dist(m_gen);
                w        = w - m_a1[0] * m_s1[0] - m_a1[1] * m_s1[1];
                m_s1[1]  = m_s1[0];
                m_s1[0]  = w;
                w        = w - m_a2[0] * m_s2[0] - m_a2[1] * m_s2[1];
                m_s2[1]  = m_s2[0];
                m_s2[0]  = w;
                return w;
            }

            unsigned       m_seed;
            std::mt19937   m_gen;
            normal<double> m_dist{0.0, 1.0};
            double         m_a1[2] = {-2.0 * 0.97 * std::cos(0.03 * 2.0 * loop_pi), 0.97 * 0.97};
            double         m_a2[2] = {-2.0 * 0.95 * std::cos(0.11 * 2.0 * loop_pi), 0.95 * 0.95};
            double         m_s1[2] = {0.0, 0.0};
            double         m_s2[2] = {0.0, 0.0};
            double         m_scale = 1.0;
        };


        /// An impulse train of period `pitch_period` through the same envelope, over a small
        /// noise, of unit RMS: voiced speech, which only both stages of the speech prewhitening
        /// whiten.
        template <typename Sample>
        std::vector<Sample> voiced_near_end(std::size_t n, unsigned seed, std::size_t pitch_period = 160) {
            std::mt19937        gen(seed);
            normal<double>      dist(0.0, 1.0);
            const double        a1[] = {-2.0 * 0.97 * std::cos(0.03 * 2.0 * loop_pi), 0.97 * 0.97};
            const double        a2[] = {-2.0 * 0.95 * std::cos(0.11 * 2.0 * loop_pi), 0.95 * 0.95};
            std::vector<double> x(n, 0.0);
            double              s1[2]  = {0.0, 0.0};
            double              s2[2]  = {0.0, 0.0};
            double              energy = 0.0;
            for (std::size_t i = 0; i < n; ++i) {
                double w = (i % pitch_period == 0) ? std::sqrt(static_cast<double>(pitch_period)) : 0.0;
                w += 0.01 * dist(gen);
                w     = w - a1[0] * s1[0] - a1[1] * s1[1];
                s1[1] = s1[0];
                s1[0] = w;
                w     = w - a2[0] * s2[0] - a2[1] * s2[1];
                s2[1] = s2[0];
                s2[0] = w;
                x[i]  = w;
                energy += w * w;
            }
            return scaled_near_end<Sample>(std::move(x), std::sqrt(static_cast<double>(n) / energy));
        }


        /// A low chord of A major (A1, C sharp 2 and E2), four harmonics each falling as 1/h, over
        /// a noise 40 dB down, of unit RMS at 48 kHz: three fundamentals defeat one pitch tap, and
        /// a dozen partials below 500 Hz a plain predictor of moderate order, the material the
        /// warped prewhitening is for.
        template <typename Sample>
        std::vector<Sample> music_near_end(std::size_t n, unsigned seed) {
            std::mt19937        gen(seed);
            normal<double>      dist(0.0, 1.0);
            const double        f0[]        = {55.0 / 48000.0, 69.296 / 48000.0, 82.407 / 48000.0};
            const double        phase[3][4] = {{0.1, 1.9, 4.2, 0.7}, {2.3, 5.1, 1.4, 3.8}, {0.9, 3.3, 5.7, 2.2}};
            std::vector<double> x(n, 0.0);
            double              energy = 0.0;
            for (std::size_t i = 0; i < n; ++i) {
                const double t = static_cast<double>(i);
                double       s = 0.0;
                for (int voice = 0; voice < 3; ++voice) {
                    for (int h = 1; h <= 4; ++h) {
                        s += (1.0 / h) * std::sin(2.0 * loop_pi * f0[voice] * h * t + phase[voice][h - 1]);
                    }
                }
                s += 0.01 * dist(gen);
                x[i] = s;
                energy += s * s;
            }
            return scaled_near_end<Sample>(std::move(x), std::sqrt(static_cast<double>(n) / energy));
        }


        // --------------------------------------------------------------------------- the metrics

        /// Whether the loop howls over the near end v: a block's residual RMS reaching
        /// `howl_rms`, 40 dB over the near end, the loudspeaker's clip bounding it above.
        template <typename Sample, typename Canceller>
        bool loop_howls(closed_loop_sim<Sample>& sim, Canceller* canceller, const std::vector<Sample>& v,
                        double howl_rms = 100.0) {
            const std::size_t b = sim.block_size();
            for (std::size_t blk = 0; blk + 1 <= v.size() / b; ++blk) {
                if (sim.step(&v[blk * b], canceller) >= howl_rms) {
                    return true;
                }
            }
            return false;
        }


        /// The same with the loop open.
        template <typename Sample>
        bool loop_howls(closed_loop_sim<Sample>& sim, std::nullptr_t, const std::vector<Sample>& v,
                        double howl_rms = 100.0) {
            return loop_howls(sim, static_cast<open_loop*>(nullptr), v, howl_rms);
        }


        /// The path's spectrum over `fft_size` frames, a power of two, its N/2 + 1 bins of the
        /// exp(-i) sum, by a complex radix-2 transform in double in place, its twiddles from the
        /// exact angle as tests/test_fft_backend.cpp's reference: the instrument's transform where
        /// this build's double engine takes none of that length (vDSP's longest is 65,536 frames).
        template <typename Sample>
        std::vector<catenae::complex<double>> radix2_spectrum(const std::vector<Sample>& path, std::size_t fft_size) {
            std::vector<double> re(fft_size, 0.0);
            std::vector<double> im(fft_size, 0.0);
            for (std::size_t i = 0; i < path.size() && i < fft_size; ++i) {
                re[i] = static_cast<double>(path[i]);
            }
            for (std::size_t i = 1, j = 0; i < fft_size; ++i) {
                std::size_t bit = fft_size >> 1u;
                for (; (j & bit) != 0u; bit >>= 1u) {
                    j ^= bit;
                }
                j ^= bit;
                if (i < j) {
                    std::swap(re[i], re[j]);
                }
            }
            for (std::size_t len = 2; len <= fft_size; len *= 2u) {
                for (std::size_t k = 0; k < len / 2u; ++k) {
                    const double angle = 2.0 * loop_pi * static_cast<double>(k) / static_cast<double>(len);
                    const double wr    = std::cos(angle);
                    const double wi    = -std::sin(angle);
                    for (std::size_t at = k; at < fft_size; at += len) {
                        const std::size_t b  = at + len / 2u;
                        const double      tr = re[b] * wr - im[b] * wi;
                        const double      ti = re[b] * wi + im[b] * wr;
                        re[b]                = re[at] - tr;
                        im[b]                = im[at] - ti;
                        re[at] += tr;
                        im[at] += ti;
                    }
                }
            }
            std::vector<catenae::complex<double>> bins(fft_size / 2 + 1);
            for (std::size_t k = 0; k < bins.size(); ++k) {
                bins[k] = {re[k], im[k]};
            }
            return bins;
        }


        /// The path's spectrum over `fft_size` frames, its N/2 + 1 bins of the exp(-i) sum: by this
        /// build's double engine where it takes that length, else by radix2_spectrum.
        template <typename Sample>
        std::vector<catenae::complex<double>> path_spectrum(const std::vector<Sample>& path, std::size_t fft_size) {
            if (!catenae::fft_accepts<double>(fft_size)) {
                return radix2_spectrum(path, fft_size);
            }
            std::vector<double> storage(catenae::fft_workspace_size<double>(fft_size));
            const auto          plan = catenae::fft_plan<double>::from_spec(
                catenae::fft_spec{fft_size}, catenae::span<double>(storage.data(), storage.size()));
            std::vector<catenae::complex<double>> frame(fft_size / 2 + 1, catenae::complex<double>{0.0, 0.0});
            for (std::size_t i = 0; i < path.size() && i < fft_size; ++i) {
                double& at = (i % 2 == 0) ? frame[i / 2].re : frame[i / 2].im;
                at         = static_cast<double>(path[i]);
            }
            std::vector<catenae::fft_plan<double>::scratch_type> scratch(catenae::fft_scratch_size<double>(fft_size));
            plan->forward(catenae::span<catenae::complex<double>>(frame.data(), frame.size()),
                          catenae::span<catenae::fft_plan<double>::scratch_type>(scratch.data(), scratch.size()));
            return frame;
        }


        /// The bound on the stable gain from the loop's magnitude: the broadband K at which the
        /// largest |K F(w)| is 1, over 8192 bins. A forward path rich in delay nearly meets the
        /// phase condition at the peak, so a measured limit sits within a few dB of it.
        template <typename Sample>
        double theoretical_msg_db(const std::vector<Sample>& feedback_path) {
            const std::vector<catenae::complex<double>> bins = path_spectrum(feedback_path, 8192);
            double                                      peak = 0.0;
            for (const catenae::complex<double>& b : bins) {
                const double mag = std::hypot(b.re, b.im);
                if (mag > peak) {
                    peak = mag;
                }
            }
            return -20.0 * std::log10(peak);
        }


        /// The stable gain the loop's phase allows (Nyquist's criterion): with L(w) = e^-jwd F(w),
        /// -20 log10 of the largest positive real value L takes where its phase crosses 0, DC and
        /// Nyquist included where positive, the crossings found on a grid of `fft_size` bins and
        /// interpolated linearly between them. On the host only: a transform of 2^20 in double.
        template <typename Sample>
        double exact_msg_db(const std::vector<Sample>& feedback_path, std::size_t forward_delay,
                            std::size_t fft_size = std::size_t{1} << 20) {
            const std::vector<catenae::complex<double>> bins    = path_spectrum(feedback_path, fft_size);
            const std::size_t                           half    = fft_size / 2;
            auto                                        loop_at = [&](std::size_t k, double& re, double& im) {
                const double        fr = bins[k].re;
                const double        fi = (k == 0 || k == half) ? 0.0 : bins[k].im;
                const std::uint64_t m = (std::uint64_t{k} * forward_delay) % fft_size;
                const double        ph = -2.0 * loop_pi * static_cast<double>(m) / static_cast<double>(fft_size);
                re = fr * std::cos(ph) - fi * std::sin(ph);
                im = fr * std::sin(ph) + fi * std::cos(ph);
            };
            double re0 = 0.0;
            double im0 = 0.0;
            loop_at(0, re0, im0);
            double best = std::max(re0, 0.0);
            for (std::size_t k = 0; k < half; ++k) {
                double re1 = 0.0;
                double im1 = 0.0;
                loop_at(k + 1, re1, im1);
                if (std::signbit(im0) != std::signbit(im1)) {
                    const double t = im0 / (im0 - im1);
                    best           = std::max(best, re0 + t * (re1 - re0));
                }
                re0 = re1;
                im0 = im1;
            }
            best = std::max(best, re0);
            return -20.0 * std::log10(best);
        }


        /// How far the exact limit moves on the M55's grid, 2^15 bins, from the hosts', 2^20: the
        /// QEMU legs take it on the coarser grid, whose transform the board's heap holds, and drive
        /// their canaries from it. dB, its magnitude.
        template <typename Sample>
        double exact_grid_difference_db(const std::vector<Sample>& feedback_path, std::size_t forward_delay) {
            return std::abs(exact_msg_db(feedback_path, forward_delay, std::size_t{1} << 15)
                            - exact_msg_db(feedback_path, forward_delay, std::size_t{1} << 20));
        }


        /// The loop's stable gain, the forward gain bisected between `lo_db` and `hi_db` to
        /// `tol_db`: each probe a fresh loop, and a copy of `canceller_template` where one is
        /// given, over the whole near end. @return the largest gain probed that did not howl.
        template <typename Sample, typename Canceller>
        double measured_msg_db(const typename closed_loop_sim<Sample>::config& loop_cfg,
                               const Canceller* canceller_template, const std::vector<Sample>& v, double lo_db,
                               double hi_db, double tol_db = 0.5) {
            auto howls_at = [&](double k_db) {
                auto cfg            = loop_cfg;
                cfg.forward_gain_db = k_db;
                closed_loop_sim<Sample> sim(std::move(cfg));
                if (canceller_template != nullptr) {
                    Canceller canceller = *canceller_template;
                    return loop_howls(sim, &canceller, v);
                }
                return loop_howls(sim, static_cast<Canceller*>(nullptr), v);
            };
            if (howls_at(lo_db)) {
                return lo_db;
            }
            while (hi_db - lo_db > tol_db) {
                const double mid = 0.5 * (lo_db + hi_db);
                if (howls_at(mid)) {
                    hi_db = mid;
                }
                else {
                    lo_db = mid;
                }
            }
            return lo_db;
        }


        /// The same with the loop open.
        template <typename Sample>
        double measured_msg_db(const typename closed_loop_sim<Sample>::config& loop_cfg, std::nullptr_t,
                               const std::vector<Sample>& v, double lo_db, double hi_db, double tol_db = 0.5) {
            return measured_msg_db(loop_cfg, static_cast<const open_loop*>(nullptr), v, lo_db, hi_db, tol_db);
        }

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_CLOSED_LOOP_H
