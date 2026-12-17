// Copyright 2026 Timothy Place
//
// The cancellers' design, 10.2: a subband canceller over catenae's stft and istft, measured against
// the library's canceller and its residual suppressor. Throwaway evidence, as the other sketches
// are: not library code, nothing builds on it, and it goes when CX's last pull request lands.
//
// Each hop of 256 frames at 16 kHz the reference and the microphone pass one stft<double, N, 256, 2>
// (a periodic Hann of N frames); in each bin k alone a canceller of L taps, L = ceil((1024 + N - 1) /
// 256), the band-to-band filter of Avargel and Cohen ("System identification in the short-time
// Fourier transform domain with crossband filtering", IEEE Trans. Audio, Speech, Lang. Process.
// 15(4), 2007) with no crossband filter, predicts the echo from the reference's last L frames of
// that bin, and the residual E = Y - Yhat goes back through istft. The update is the library's
// Kalman rule in its diagonal form, per bin and tap: Psi = a Psi + (1 - a)|E|^2, D = sum_l P_l
// |X_l|^2 + Psi + r, W_l += P_l conj(X_l) E / D, P_l = A^2 (1 - P_l |X_l|^2 / D) P_l + (1 - A^2)
// |W_l|^2, its A, a, r and first P the echo preset's at this hop. The suppressor's rule
// (src/residual_suppressor.cpp's coherence, leakage, Wiener gain, low band and smoothing, its
// numbers the echo preset's at this hop) runs on the same frames, each bin's gain applied to E
// before the inverse: one transform for both, where the library's chain takes a second segment of
// eight hops for the suppressor. The sketch has no comfort noise and no receive guard, which only
// favours its transparency, and no latch or rescue.
//
//   subband table          the rows the design's 10.2 quotes
//   subband cost WHICH     100 hops of one processor, for callgrind (run.sh counts them)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "cancellers/itu_levels.h"
#include "cancellers/itu_signals.h"
#include "cancellers/portable_random.h"
#include "catenae/canceller.h"
#include "catenae/residual_suppressor.h"
#include "catenae/stft.h"
#include "rooms/rir_cabin.h"
#include "rooms/rir_studio.h"

namespace {

    namespace itu = catenae_test::cancellers::itu;
    using cplx    = catenae::complex<double>;

    constexpr double      fs        = 16000.0;
    constexpr std::size_t hop       = 256;
    constexpr std::size_t path_taps = 1024;


    /// MuTap's room at 16 kHz through P.501's converter, its first 1024 taps at unit energy (the
    /// G.168 rows' path at 16 kHz, itu_chain.h's compliance_path).
    std::vector<double> room_path(bool cabin) {
        const float*        rir = cabin ? catenae_test::rooms::cabin : catenae_test::rooms::studio;
        std::vector<double> p(rir, rir + 4096);
        p = itu::resample(p, 48000.0, fs, 0);
        p.resize(path_taps);
        double e = 0.0;
        for (const double v : p) {
            e += v * v;
        }
        for (double& v : p) {
            v /= std::sqrt(e);
        }
        return p;
    }


    /// The echo: x through the path, sample by sample.
    std::vector<double> convolve(const std::vector<double>& x, const std::vector<double>& h) {
        std::vector<double> d(x.size(), 0.0);
        for (std::size_t n = 0; n < x.size(); ++n) {
            double acc = 0.0;
            for (std::size_t k = 0; k < h.size() && k <= n; ++k) {
                acc += h[k] * x[n - k];
            }
            d[n] = acc;
        }
        return d;
    }


    /// A processor of hops: the far end and the microphone in, the residual and the send out, the
    /// send `latency()` frames late; `freeze()` stops its adaptation.
    class processor {
      public:
        processor()                            = default;
        processor(const processor&)            = delete;
        processor& operator=(const processor&) = delete;
        virtual ~processor()                   = default;

        virtual void        process(const double* x, const double* y, double* e, double* send) noexcept = 0;
        virtual void        freeze() noexcept                                                           = 0;
        virtual std::size_t latency() const noexcept                                                    = 0; ///< e's
        virtual std::size_t send_latency() const noexcept                                               = 0;
        virtual unsigned    rescues() const noexcept                                                    = 0;
    };


    /// The echo presets' numbers at hop 256 and 16 kHz.
    catenae::canceller_numbers<double> canceller_numbers() {
        const auto c = catenae::canceller_design<double, 1, 1, hop>::from_spec(
            catenae::canceller_spec<double, 1, 1>::echo(fs));
        return c->numbers();
    }

    catenae::residual_suppressor_numbers<double> suppressor_numbers() {
        const auto s = catenae::residual_suppressor_design<double, hop>::from_spec(
            catenae::residual_suppressor_spec<double>::echo(fs, hop));
        return s->numbers();
    }


    /// The library's chain: canceller<double, 1, 1, 256, 4> into residual_suppressor<double, 1, 1,
    /// 256, 8>, each at its echo preset, as the G.168 rows run it at 16 kHz.
    class library_chain final : public processor {
        using canceller_t  = catenae::canceller<double, 1, 1, hop, path_taps / hop>;
        using suppressor_t = catenae::residual_suppressor<double, 1, 1, hop, 8>;

      public:
        /// The chain; `rescues` false sets the canceller's drop and shadow rescues off.
        explicit library_chain(bool rescues = true)
        : m_numbers(without_rescues(canceller_numbers(), rescues))
        , m_canceller(canceller_t::design_type::from_table(m_numbers))
        , m_suppressor(suppressor_t::design_type::from_table(suppressor_numbers()))
        , m_cs(std::make_unique<canceller_t::state>())
        , m_cw(std::make_unique<canceller_t::workspace>())
        , m_ss(std::make_unique<suppressor_t::state>())
        , m_sw(std::make_unique<suppressor_t::workspace>())
        , m_in(2 * hop)
        , m_mid(3 * hop)
        , m_out(hop) {
            m_canceller.reset(*m_cs);
            m_suppressor.reset(*m_ss);
        }

        static catenae::canceller_numbers<double> without_rescues(catenae::canceller_numbers<double> n, bool keep) {
            if (!keep) {
                n.rescue_drop_ratio = 0.0;
                n.shadow_ratio      = 0.0;
            }
            return n;
        }

        void process(const double* x, const double* y, double* e, double* send) noexcept override {
            for (std::size_t i = 0; i < hop; ++i) {
                m_in[2 * i]     = x[i];
                m_in[2 * i + 1] = y[i];
            }
            static_cast<void>(m_canceller.run(*m_cs, *m_cw, m_in, m_mid));
            static_cast<void>(m_suppressor.run(*m_ss, *m_sw, m_mid, m_out));
            for (std::size_t i = 0; i < hop; ++i) {
                e[i]    = m_mid[3 * i + 1];
                send[i] = m_out[i];
            }
        }

        void freeze() noexcept override {
            catenae::canceller_numbers<double> n = m_numbers;
            n.adapt                              = false;
            m_canceller.set_design(canceller_t::design_type::from_table(n));
        }

        std::size_t latency() const noexcept override {
            return 0;
        }

        std::size_t send_latency() const noexcept override {
            return hop;
        }

        unsigned rescues() const noexcept override {
            return canceller_t::reading(*m_cs).microphones[0].rescues;
        }

      private:
        catenae::canceller_numbers<double>       m_numbers;
        canceller_t                              m_canceller;
        suppressor_t                             m_suppressor;
        std::unique_ptr<canceller_t::state>      m_cs;
        std::unique_ptr<canceller_t::workspace>  m_cw;
        std::unique_ptr<suppressor_t::state>     m_ss;
        std::unique_ptr<suppressor_t::workspace> m_sw;
        std::vector<double>                      m_in;
        std::vector<double>                      m_mid;
        std::vector<double>                      m_out;
    };


    /// The subband chain of segment N: the per-bin Kalman canceller and the suppressor's rule on
    /// one STFT's frames.
    template <std::size_t N>
    class subband_chain final : public processor {
      public:
        static constexpr std::size_t bins = N / 2 + 1;
        static constexpr std::size_t taps = (path_taps + N - 1 + hop - 1) / hop;

      private:
        using analysis  = catenae::stft<double, N, hop, 2>;
        using synthesis = catenae::istft<double, N, hop, 2>;

        struct bin_state {
            std::array<cplx, taps>   x{};    ///< the reference's last frames, newest first
            std::array<cplx, taps>   w{};    ///< the band-to-band filter
            std::array<double, taps> p{};    ///< its covariance
            double                   psi{};  ///< the residual's smoothed power
            cplx                     cross{}; ///< the suppressor's spectra, as its kernel's
            double                   mic{};
            double                   echo{};
            double                   residual{};
            double                   leakage{};
            double                   gain{1.0};
            std::uint32_t            certified{};
        };

      public:
        subband_chain()
        : m_analysis(catenae::window::hann)
        , m_synthesis(catenae::window::hann)
        , m_kalman(canceller_numbers())
        , m_rule(suppressor_numbers())
        , m_as(std::make_unique<typename analysis::state>())
        , m_aw(std::make_unique<typename analysis::workspace>())
        , m_ss(std::make_unique<typename synthesis::state>())
        , m_sw(std::make_unique<typename synthesis::workspace>())
        , m_bins(bins)
        , m_in(2 * hop)
        , m_frame(2 * bins)
        , m_back(2 * bins)
        , m_out(2 * hop) {
            std::memset(m_as.get(), 0, sizeof(typename analysis::state));
            m_synthesis.reset(*m_ss);
            // The low band's bins at this segment, as the designer counts them at its own.
            const double edge   = 300.0 * static_cast<double>(N) / fs;
            m_rule.low_band_bins = edge < static_cast<double>(bins - 1) ? static_cast<std::uint32_t>(edge) + 1u
                                                                        : static_cast<std::uint32_t>(bins);
            for (bin_state& b : m_bins) {
                double p = m_kalman.initial_uncertainty;
                for (std::size_t l = 0; l < taps; ++l) {
                    b.p[l] = p;
                    p *= m_kalman.uncertainty_decay;
                }
            }
        }

        void process(const double* x, const double* y, double* e, double* send) noexcept override {
            for (std::size_t i = 0; i < hop; ++i) {
                m_in[2 * i]     = x[i];
                m_in[2 * i + 1] = y[i];
            }
            static_cast<void>(m_analysis.run(*m_as, *m_aw, m_in, m_frame));
            for (std::size_t k = 0; k < bins; ++k) {
                bin(k, m_frame[k], m_frame[bins + k], m_back[k], m_back[bins + k]);
            }
            static_cast<void>(m_synthesis.run(*m_ss, *m_sw, m_back, m_out));
            for (std::size_t i = 0; i < hop; ++i) {
                e[i]    = m_out[2 * i];
                send[i] = m_out[2 * i + 1];
            }
        }

        void freeze() noexcept override {
            m_adapt = false;
        }

        std::size_t latency() const noexcept override {
            return N - hop;
        }

        std::size_t send_latency() const noexcept override {
            return N - hop;
        }

        unsigned rescues() const noexcept override {
            return 0;
        }

      private:
        static double power(const cplx& v) noexcept {
            return v.re * v.re + v.im * v.im;
        }

        /// One bin: the canceller's estimate and update, then the suppressor's rule on its residual.
        void bin(std::size_t k, const cplx& xk, const cplx& yk, cplx& ek_out, cplx& sk_out) noexcept {
            bin_state& b = m_bins[k];
            for (std::size_t l = taps - 1; l > 0; --l) {
                b.x[l] = b.x[l - 1];
            }
            b.x[0]    = xk;
            cplx yhat = {0.0, 0.0};
            for (std::size_t l = 0; l < taps; ++l) {
                yhat.re += b.w[l].re * b.x[l].re - b.w[l].im * b.x[l].im;
                yhat.im += b.w[l].re * b.x[l].im + b.w[l].im * b.x[l].re;
            }
            const cplx   ek = {yk.re - yhat.re, yk.im - yhat.im};
            const double pe = power(ek);
            if (m_adapt) {
                const double a = m_kalman.noise_smoothing;
                b.psi          = a * b.psi + (1.0 - a) * pe;
                double d       = b.psi + m_kalman.regularization;
                for (std::size_t l = 0; l < taps; ++l) {
                    d += b.p[l] * power(b.x[l]);
                }
                const double a2 = m_kalman.transition * m_kalman.transition;
                for (std::size_t l = 0; l < taps; ++l) {
                    const double mu = b.p[l] / d;
                    // W += mu conj(X) E
                    b.w[l].re += mu * (b.x[l].re * ek.re + b.x[l].im * ek.im);
                    b.w[l].im += mu * (b.x[l].re * ek.im - b.x[l].im * ek.re);
                    b.p[l] = a2 * (1.0 - mu * power(b.x[l])) * b.p[l] + (1.0 - a2) * power(b.w[l]);
                }
            }
            // The suppressor's rule, its kernel's expressions, on the microphone and the estimate.
            const double eps = 1e-20;
            const double a_r = m_rule.leakage_smoothing;
            const double pd  = power(yk) + eps;
            const double py  = power(yhat) + eps;
            const double pr  = pe + eps;
            b.cross.re += (1.0 - a_r) * ((yk.re * yhat.re + yk.im * yhat.im) - b.cross.re);
            b.cross.im += (1.0 - a_r) * ((yk.im * yhat.re - yk.re * yhat.im) - b.cross.im);
            b.mic += (1.0 - a_r) * (pd - b.mic);
            b.echo += (1.0 - a_r) * (py - b.echo);
            b.residual += (1.0 - a_r) * (pr - b.residual);
            double coh = power(b.cross) / (b.mic * b.echo + eps);
            coh        = coh > 1.0 ? 1.0 : coh;
            if (b.echo <= eps * 100.0) {
                coh = 0.0;
            }
            if (coh > m_rule.leakage_gate) {
                b.leakage += (1.0 - a_r) * (b.residual / (b.echo + eps) - b.leakage);
            }
            const double se = b.residual > pr ? b.residual : pr;
            double       r  = b.leakage * b.echo / (se + eps);
            r               = r > 1.0 ? 1.0 : r;
            double g        = 1.0 - m_rule.over_subtraction * r;
            g = g < m_rule.suppression_floor ? m_rule.suppression_floor : (g > 1.0 ? 1.0 : g);
            if (k < m_rule.low_band_bins) {
                if (b.echo > eps * 100.0) {
                    if (coh > m_rule.leakage_gate) {
                        b.certified = std::min(b.certified + 1u, m_rule.low_band_certify);
                    }
                    else {
                        b.certified = 0;
                    }
                }
                if (b.certified < m_rule.low_band_certify && g < m_rule.low_band_floor) {
                    g = m_rule.low_band_floor;
                }
            }
            if (m_rule.release_snap > 0.0 && g > m_rule.release_snap * b.gain) {
                b.gain = g;
            }
            else {
                const double a_g = g < b.gain ? m_rule.gain_attack : m_rule.gain_release;
                b.gain += (1.0 - a_g) * (g - b.gain);
            }
            ek_out = ek;
            sk_out = {b.gain * ek.re, b.gain * ek.im};
        }

        analysis                                     m_analysis;
        synthesis                                    m_synthesis;
        catenae::canceller_numbers<double>           m_kalman;
        catenae::residual_suppressor_numbers<double> m_rule;
        std::unique_ptr<typename analysis::state>    m_as;
        std::unique_ptr<typename analysis::workspace>  m_aw;
        std::unique_ptr<typename synthesis::state>     m_ss;
        std::unique_ptr<typename synthesis::workspace> m_sw;
        std::vector<bin_state>                         m_bins;
        std::vector<double>                            m_in;
        std::vector<cplx>                              m_frame;
        std::vector<cplx>                              m_back;
        std::vector<double>                            m_out;
        bool                                           m_adapt = true;
    };


    std::unique_ptr<processor> make(const std::string& which) {
        if (which == "library") {
            return std::make_unique<library_chain>();
        }
        if (which == "norescue") {
            return std::make_unique<library_chain>(false);
        }
        if (which == "sub512") {
            return std::make_unique<subband_chain<512>>();
        }
        if (which == "sub1024") {
            return std::make_unique<subband_chain<1024>>();
        }
        return std::make_unique<subband_chain<2048>>();
    }

    const char* const processors[] = {"library", "sub512", "sub1024", "sub2048"};


    /// A run's outputs over whole signals: the residual and the send, each as the processor wrote it.
    struct run_out {
        std::vector<double> e;
        std::vector<double> send;
    };

    run_out run(processor& p, const std::vector<double>& x, const std::vector<double>& y) {
        run_out           o{std::vector<double>(x.size(), 0.0), std::vector<double>(x.size(), 0.0)};
        const std::size_t hops = x.size() / hop;
        for (std::size_t h = 0; h < hops; ++h) {
            p.process(&x[h * hop], &y[h * hop], &o.e[h * hop], &o.send[h * hop]);
        }
        return o;
    }


    /// The true echo's suppression over [t0, t1) s: d^2 over (e - v)^2, e read `lat` frames later.
    double suppression_db(const std::vector<double>& d, const std::vector<double>& v, const std::vector<double>& e,
                          std::size_t lat, double t0, double t1) {
        double num = 0.0;
        double den = 0.0;
        for (auto n = static_cast<std::size_t>(t0 * fs); n < static_cast<std::size_t>(t1 * fs); ++n) {
            if (n + lat >= e.size()) {
                break;
            }
            const double r = e[n + lat] - v[n];
            num += d[n] * d[n];
            den += r * r;
        }
        return 10.0 * std::log10(num / den);
    }


    /// White noise of unit variance from `seed`.
    std::vector<double> white(std::size_t n, unsigned seed) {
        std::mt19937                               gen(seed);
        catenae_test::cancellers::normal<double>   dist(0.0, 1.0);
        std::vector<double>                        x(n);
        for (double& v : x) {
            v = dist(gen);
        }
        return x;
    }


    /// The shaped CSS at -16 dBm0, at least `n` frames, cut to `n`.
    std::vector<double> css(std::size_t n, unsigned seed) {
        itu::css_config cc;
        cc.shaped = true;
        cc.seed   = seed;
        cc.periods = 1;
        const std::size_t one = itu::make_css_at(cc, fs).size();
        cc.periods            = n / one + 2;
        std::vector<double> x = itu::make_css_at(cc, fs);
        x.resize(n);
        itu::set_level_dbm0(x, -16.0);
        return x;
    }


    /// Single talk on the bare canceller: its suppression converging and converged, and its
    /// misalignment in the output's sense, frozen, over 2 s of fresh white noise (the echo's error
    /// power over its power), so that a canceller with no taps of its own is measured alike.
    void single_talk(const char* name, bool cabin, bool coloured) {
        const std::vector<double> h = room_path(cabin);
        const auto                n = static_cast<std::size_t>(30 * fs);
        std::vector<double>       x = coloured ? css(n, 501) : white(n, 11);
        if (!coloured) {
            itu::set_level_dbm0(x, -16.0);
        }
        const std::vector<double> d  = convolve(x, h);
        double                    pd = 0.0;
        for (const double v : d) {
            pd += v * v;
        }
        std::vector<double> v = white(n, 12);
        const double        g = std::sqrt(pd / static_cast<double>(n)) * std::pow(10.0, -40.0 / 20.0);
        std::vector<double> y(n);
        for (std::size_t i = 0; i < n; ++i) {
            v[i] *= g;
            y[i] = d[i] + v[i];
        }
        std::vector<double> probe = white(static_cast<std::size_t>(2 * fs), 13);
        itu::set_level_dbm0(probe, -16.0);
        const std::vector<double> dp = convolve(probe, h);
        for (const char* which : processors) {
            std::unique_ptr<processor> p   = make(which);
            const run_out              o   = run(*p, x, y);
            const double               s2  = suppression_db(d, v, o.e, p->latency(), 2.0, 5.0);
            const double               s25 = suppression_db(d, v, o.e, p->latency(), 25.0, 30.0 - 0.2);
            // Frozen, the probe after the run: its history continues from the run's last hop.
            p->freeze();
            const run_out             f = run(*p, probe, dp);
            const std::vector<double> zero(dp.size(), 0.0);
            const double              mis = -suppression_db(dp, zero, f.e, p->latency(), 0.5, 2.0 - 0.2);
            std::printf("[ subband ] single talk, %s, %s, %-7s: suppression 2-5 s %6.1f dB, 25-30 s %6.1f dB, "
                        "misalignment %6.1f dB\n",
                        cabin ? "cabin" : "studio", coloured ? "CSS" : "white", which, s2, s25, mis);
        }
        static_cast<void>(name);
    }


    /// The chain converged on 30 periods of the shaped CSS at -16 dBm0, then 8 s of P.501's AM-FM
    /// pair, the near end at `send_dbpa`, as test_itu_doubletalk.cpp runs them on the cabin.
    struct dt_result {
        double send_integrated;
        double send_worst;
        double echo_loss_worst;
        double   suppression; ///< the bare canceller's, over the settled half
        unsigned rescues;     ///< the library canceller's, over the run
    };

    dt_result double_talk(const char* which, double send_dbpa) {
        const std::vector<double> h = room_path(true);
        std::unique_ptr<processor> p = make(which);
        itu::css_config           cc;
        cc.periods             = 30;
        cc.shaped              = true;
        cc.seed                = 501;
        std::vector<double> xc = itu::make_css_at(cc, fs);
        itu::set_level_dbm0(xc, -16.0);
        xc.resize(xc.size() / hop * hop);
        const auto                n_dt = static_cast<std::size_t>(8 * fs);
        std::vector<double>       x    = itu::make_amfm(itu::amfm_receive_plan(), n_dt, fs);
        itu::set_level_dbm0(x, -16.0);
        std::vector<double>       v  = itu::make_amfm(itu::amfm_send_plan(), n_dt, fs);
        const double              vg = itu::dbpa_to_rms(send_dbpa) / itu::rms_of(v.data(), v.size());
        for (double& s : v) {
            s *= vg;
        }
        // One signal: the convergence and then the double talk, the echo continuous across them.
        std::vector<double> xa = xc;
        xa.insert(xa.end(), x.begin(), x.end());
        std::vector<double> va(xc.size(), 0.0);
        va.insert(va.end(), v.begin(), v.end());
        const std::vector<double> da = convolve(xa, h);
        std::vector<double>       ya(xa.size());
        for (std::size_t i = 0; i < ya.size(); ++i) {
            ya[i] = da[i] + va[i];
        }
        const run_out     o   = run(*p, xa, ya);
        const std::size_t at  = xc.size();
        const std::size_t sl  = p->send_latency();
        // The settled half, each signal read where the send's frames are: its last `sl` frames
        // are past the run's end, so the half is that much shorter for every processor alike.
        const std::size_t len = n_dt / 2 - sl;
        const auto        cut = [&](const std::vector<double>& s, std::size_t lat) {
            return std::vector<double>(s.begin() + static_cast<std::ptrdiff_t>(at + n_dt / 2 + lat),
                                       s.begin() + static_cast<std::ptrdiff_t>(at + n_dt / 2 + lat + len));
        };
        const std::vector<double> vh = cut(va, 0);
        const std::vector<double> xh = cut(xa, 0);
        const std::vector<double> oh = cut(o.send, sl);
        const itu::amfm_plan sp = itu::amfm_send_plan();
        const itu::amfm_plan rp = itu::amfm_receive_plan();
        dt_result            r{};
        r.send_integrated = itu::comb_band_level_db(vh, sp, 0.0, fs) - itu::comb_band_level_db(oh, sp, 0.0, fs);
        const auto band   = [&](const std::vector<double>& in, const itu::amfm_plan& plan, std::size_t b) {
            itu::amfm_plan one;
            one.f0.push_back(plan.f0[b]);
            one.df.push_back(plan.df[b]);
            return itu::comb_band_level_db(in, one, 0.0, fs) - itu::comb_band_level_db(oh, one, 0.0, fs);
        };
        r.send_worst = -1e9;
        for (std::size_t b = 0; b < sp.f0.size(); ++b) {
            if (sp.f0[b] >= 200.0 && sp.f0[b] <= 6900.0 && sp.f0[b] <= fs / 2 * 0.9) {
                r.send_worst = std::max(r.send_worst, band(vh, sp, b));
            }
        }
        r.echo_loss_worst = 1e9;
        for (std::size_t b = 0; b < rp.f0.size(); ++b) {
            if (rp.f0[b] >= 200.0 && rp.f0[b] <= 6950.0 && rp.f0[b] <= fs / 2 * 0.9) {
                r.echo_loss_worst = std::min(r.echo_loss_worst, band(xh, rp, b));
            }
        }
        r.suppression = suppression_db(da, va, o.e, p->latency(), static_cast<double>(at + n_dt / 2) / fs,
                                       static_cast<double>(at + n_dt) / fs - 0.2);
        r.rescues     = p->rescues();
        return r;
    }


    /// The bare canceller under a near end that overlaps the far end in frequency: converged on
    /// 30 periods of the shaped CSS at -16 dBm0, then 8 s of it on with the double-talk CSS of
    /// another seed at -1.7 dBPa as the near end; its suppression over the second half. The AM-FM
    /// pair's combs are interleaved, so a fine enough STFT holds its two talkers in bins apart.
    double css_double_talk(const char* which, unsigned& rescues) {
        const std::vector<double>  h = room_path(true);
        std::unique_ptr<processor> p = make(which);
        const auto                 n_dt = static_cast<std::size_t>(8 * fs);
        itu::css_config            cc;
        cc.periods = 30;
        cc.shaped  = true;
        cc.seed    = 777;
        std::vector<double> xc = itu::make_css_at(cc, fs);
        xc.resize(xc.size() / hop * hop);
        const std::size_t at = xc.size();
        const std::vector<double> more = css(n_dt, 778);
        xc.insert(xc.end(), more.begin(), more.end());
        itu::set_level_dbm0(xc, -16.0);
        itu::css_config cd;
        cd.periods             = 30;
        cd.kind                = itu::css_kind::double_talk;
        cd.shaped              = true;
        std::vector<double> vd = itu::make_css_at(cd, fs);
        vd.resize(n_dt, 0.0);
        const double vg = itu::dbpa_to_rms(-1.7) / itu::rms_of(vd.data(), vd.size());
        std::vector<double> va(at, 0.0);
        for (const double v : vd) {
            va.push_back(v * vg);
        }
        const std::vector<double> da = convolve(xc, h);
        std::vector<double>       ya(xc.size());
        for (std::size_t i = 0; i < ya.size(); ++i) {
            ya[i] = da[i] + va[i];
        }
        const run_out o = run(*p, xc, ya);
        rescues         = p->rescues();
        return suppression_db(da, va, o.e, p->latency(), static_cast<double>(at + n_dt / 2) / fs,
                              static_cast<double>(at + n_dt) / fs - 0.2);
    }


    void table() {
        for (const char* which : processors) {
            std::unique_ptr<processor> p = make(which);
            std::printf("[ subband ] latency, %-7s: residual %zu frames, send %zu frames\n", which, p->latency(),
                        p->send_latency());
        }
        for (const bool cabin : {true, false}) {
            for (const bool coloured : {false, true}) {
                single_talk("", cabin, coloured);
            }
        }
        for (const char* which : {"library", "norescue", "sub512", "sub1024", "sub2048"}) {
            const dt_result loud  = double_talk(which, -1.7);
            const dt_result quiet = double_talk(which, -25.7);
            std::printf("[ subband ] double talk, %-7s: send attenuation at -1.7 dBPa %5.2f dB integrated, %5.2f "
                        "worst band; echo loss at -25.7 dBPa %5.1f dB worst band; the canceller's suppression in "
                        "the loud double talk %5.1f dB, in the quiet %5.1f dB; rescues %u and %u\n",
                        which, loud.send_integrated, loud.send_worst, quiet.echo_loss_worst, loud.suppression,
                        quiet.suppression, loud.rescues, quiet.rescues);
        }
        for (const char* which : {"library", "norescue", "sub512", "sub1024", "sub2048"}) {
            unsigned     rescues = 0;
            const double s       = css_double_talk(which, rescues);
            std::printf("[ subband ] double talk on the CSS, %-7s: the canceller's suppression %5.1f dB, rescues %u\n",
                        which, s, rescues);
        }
    }


    /// 100 hops of one processor after 100 to warm it, for callgrind's toggle on `measured_hops`.
    __attribute__((noinline)) void measured_hops(processor& p, const std::vector<double>& x, const std::vector<double>& y,
                                                 std::vector<double>& e, std::vector<double>& s) {
        for (std::size_t h = 100; h < 200; ++h) {
            p.process(&x[h * hop], &y[h * hop], &e[h * hop], &s[h * hop]);
        }
    }

    void cost(const std::string& which) {
        std::unique_ptr<processor> p = make(which);
        const std::vector<double>  x = css(200 * hop, 501);
        const std::vector<double>  d = convolve(x, room_path(true));
        std::vector<double>        e(x.size());
        std::vector<double>        s(x.size());
        for (std::size_t h = 0; h < 100; ++h) {
            p->process(&x[h * hop], &d[h * hop], &e[h * hop], &s[h * hop]);
        }
        measured_hops(*p, x, d, e, s);
        std::printf("[ subband ] cost, %s: %.6f\n", which.c_str(), s[199 * hop]);
    }

} // namespace


int main(int argc, char** argv) {
    if (argc >= 3 && std::string(argv[1]) == "cost") {
        cost(argv[2]);
        return 0;
    }
    table();
    return 0;
}
