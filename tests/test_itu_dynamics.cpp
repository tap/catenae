/// @file test_itu_dynamics.cpp
/// @brief The dynamic rows of P.1110, P.1120 and P.340 on the canceller into the suppressor: the
/// send's build-up and hangover, the transmitted noise, comfort noise and pumping, Annex E's sweep
/// of the closed loop and the algorithmic delay.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/test_itu_dynamics.cpp at c6ce7a7 (NOTICE.md), each row's scene and gates
// MuTap's, on the chain `test_itu_echo.cpp` measures (tests/support/cancellers/itu_chain.h); Annex
// E's loop is the battery's closed loop (tests/support/cancellers/closed_loop.h). The chain does
// nothing to the receive path, so the receive rows (its activation and its range of attenuation)
// have no test, and the send's switched range is the receive guard's, below 14 dB until the
// canceller certifies its convergence. Each row prints what it measured at each rate (the "[ itu ]"
// lines); what MuTap's code prints here is in the design's 12.7. Built with CATENAE_TEST_CLAIMS a row
// runs at 48 and 16 kHz, its canary at the rates `required_rates()` gives.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/closed_loop.h"
#include "cancellers/itu_chain.h"

#if CATENAE_TEST_ITU_ROWS

namespace {

    namespace cn  = catenae_test::cancellers;
    namespace itu = catenae_test::cancellers::itu;

    template <typename S>
    class itu_dynamics : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(itu_dynamics, formats, ); // the empty name generator: Clang asks for the third argument


    /// x scaled to `dbpa` dBPa by its RMS over its first `n` frames, all of it when `n` is 0.
    void scale_to_dbpa(std::vector<double>& x, double dbpa, std::size_t n = 0) {
        const double g = itu::dbpa_to_rms(dbpa) / itu::rms_of(x.data(), n == 0 ? x.size() : n);
        for (double& s : x) {
            s *= g;
        }
    }


    /// The power of x over [a, b), dB.
    double power_db(const std::vector<double>& x, std::size_t a, std::size_t b) {
        double p = 0.0;
        for (std::size_t i = a; i < b; ++i) {
            p += x[i] * x[i];
        }
        return 10.0 * std::log10(p / static_cast<double>(b - a));
    }


    // P.1110 11.11.8, P.1120 11.12 and P.340's build-up: the near end's double-talk CSS starts at
    // -26 dBPa, the activation level, after a second of idle; the time until the send's A-weighted
    // 5 ms level is within 3 dB of its settled median. The requirement 50 ms, the target 25; the
    // gate 25.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-029, scope=function)
    // @relation(CAT-CANCELLER-059, scope=function)
    TYPED_TEST(itu_dynamics, SendActivationBuildUp) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            itu::css_config             cd;
            cd.periods            = 10;
            cd.kind               = itu::css_kind::double_talk;
            cd.shaped             = true;
            std::vector<double> v = itu::make_css_at(cd, rs.fs);
            scale_to_dbpa(v, -26.0);
            const auto          pre = static_cast<std::size_t>(1.0 * rs.fs);
            std::vector<double> vv(pre, 0.0);
            vv.insert(vv.end(), v.begin(), v.end());
            const std::vector<double> x(vv.size(), 0.0);
            const itu::chain_run rr = itu::run_chain(c, itu::compliance_path(itu::room::cabin, rs), rs.hop, x, &vv);
            EXPECT_EQ(itu::rescues(c), 0u) << "fs " << rs.fs;

            const std::vector<double> tr =
                itu::exp_level_meter(rs.fs, 0.005).trace_dbm0(itu::a_weighting(rs.fs).apply(rr.out));
            ASSERT_GE(tr.size(), pre + static_cast<std::size_t>(2 * rs.fs));
            const std::size_t   s0 = pre + static_cast<std::size_t>(rs.fs);
            std::vector<double> settled(tr.begin() + static_cast<std::ptrdiff_t>(s0),
                                        tr.begin() + static_cast<std::ptrdiff_t>(s0 + static_cast<std::size_t>(rs.fs)));
            std::nth_element(settled.begin(), settled.begin() + static_cast<std::ptrdiff_t>(settled.size() / 2),
                             settled.end());
            const double target = settled[settled.size() / 2];
            std::size_t  t_hit  = tr.size();
            for (std::size_t i = pre; i < tr.size(); ++i) {
                if (tr[i] >= target - 3.0) {
                    t_hit = i - pre;
                    break;
                }
            }
            const double t_hit_ms = 1000.0 * static_cast<double>(t_hit) / rs.fs;
            itu::measured<sample>("SendActivationBuildUp, ms", rs, t_hit_ms);
            EXPECT_LE(t_hit_ms, itu::expected<sample>({{25.0, 25.0}, {25.0, 25.0}}, rs)) << "fs " << rs.fs;
        }
    }


    // P.340's hangover: converged on the CSS, then 4 s of the AM-FM pair, the near end at -1.7 dBPa,
    // and 2 s of the far end alone; the return loss after the double talk ends. P.340's requirement,
    // provisional, 20 dB within 1 s; the target 26 dB within 0.5 s. The gates 26 by 0.5 s at 48 kHz
    // and 15 at 16, where the target is missed, and 20 by 1 s at both.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-030, scope=function)
    // @relation(CAT-CANCELLER-059, scope=function)
    TYPED_TEST(itu_dynamics, HangoverRecoveryAfterDoubleTalk) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            cn::echo_sim                sim(itu::compliance_path(itu::room::cabin, rs), rs.hop);
            itu::css_config             cc;
            cc.periods             = 30;
            cc.shaped              = true;
            std::vector<double> xc = itu::make_css_at(cc, rs.fs);
            itu::set_level_dbm0(xc, -16.0);
            static_cast<void>(itu::run_chain_on(sim, c, xc));

            const auto          n_dt = static_cast<std::size_t>(4 * rs.fs);
            const auto          n_st = static_cast<std::size_t>(2 * rs.fs);
            std::vector<double> x    = itu::make_amfm(itu::amfm_receive_plan(), n_dt + n_st, rs.fs);
            itu::set_level_dbm0(x, -16.0);
            std::vector<double> v = itu::make_amfm(itu::amfm_send_plan(), n_dt + n_st, rs.fs);
            scale_to_dbpa(v, -1.7);
            std::fill(v.begin() + static_cast<std::ptrdiff_t>(n_dt), v.end(), 0.0);
            const itu::chain_run rr = itu::run_chain_on(sim, c, x, &v);
            EXPECT_EQ(itu::rescues(c), 0u) << "fs " << rs.fs;
            const itu::erl_reader erl(rr.echo, rr.out, rs.fs);
            const double          t_end = static_cast<double>(n_dt) / rs.fs;
            itu::measured<sample>("HangoverRecovery, by 0.5 s", rs, erl.by(t_end + 0.5));
            itu::measured<sample>("HangoverRecovery, by 1.0 s", rs, erl.by(t_end + 1.0));
            EXPECT_GE(erl.by(t_end + 0.5), itu::expected<sample>({{26.0, 15.0}, {26.0, 15.0}}, rs)) << "fs " << rs.fs;
            EXPECT_GE(erl.by(t_end + 1.0), itu::expected<sample>({{20.0, 20.0}, {20.0, 20.0}}, rs)) << "fs " << rs.fs;
        }
    }


    // P.340's fluctuation of the transmitted noise: Hoth noise at -46 dBm0 at the microphone and no
    // far end for 10 s; the span of the send's A-weighted 35 ms level after the first second. The
    // requirement 6 dB; the gate 3.5, the noise's own span being about 3.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-031, scope=function)
    // @relation(CAT-CANCELLER-059, scope=function)
    TYPED_TEST(itu_dynamics, TransmittedNoiseFluctuation) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            const auto                  n = static_cast<std::size_t>(10 * rs.fs);
            const std::vector<double>   x(n, 0.0);
            std::vector<double>         noise = itu::make_hoth_noise(n, 7, rs.fs);
            itu::set_level_dbm0(noise, -46.0);
            const itu::chain_run rr = itu::run_chain(c, itu::compliance_path(itu::room::cabin, rs), rs.hop, x, &noise);
            EXPECT_EQ(itu::rescues(c), 0u) << "fs " << rs.fs;
            const std::vector<double> tr   = itu::level_trace_dbm0a(rr.out, rs.fs);
            double                    vmax = -1e9;
            double                    vmin = 1e9;
            for (auto i = static_cast<std::size_t>(1.0 * rs.fs); i < tr.size(); ++i) {
                vmax = std::max(vmax, tr[i]);
                vmin = std::min(vmin, tr[i]);
            }
            itu::measured<sample>("TransmittedNoiseFluctuation, span", rs, vmax - vmin);
            EXPECT_LE(vmax - vmin, itu::expected<sample>({{3.5, 3.5}, {3.5, 3.5}}, rs)) << "fs " << rs.fs;
        }
    }


    // P.1110 11.13 and P.1120 11.14, comfort noise: Hoth noise at -46 dBm0 throughout, the far end's
    // CSS for the first 10 s; the send's A-weighted level while the far end talks over its level in
    // quiet, and their spectra band by band. The requirement +2 and -5 dB, the target +1 and -2.5,
    // the gates the target; the half mask's 6 dB to 800 Hz, 5 to 1.6 kHz and 3 above.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-032, scope=function)
    // @relation(CAT-CANCELLER-059, scope=function)
    TYPED_TEST(itu_dynamics, ComfortNoiseLevelAndSpectrum) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            const auto                  n_half = static_cast<std::size_t>(10 * rs.fs);
            itu::css_config             cc;
            cc.periods            = 28;
            cc.shaped             = true;
            std::vector<double> x = itu::make_css_at(cc, rs.fs);
            itu::set_level_dbm0(x, -16.0);
            x.resize(2 * n_half, 0.0);
            std::vector<double> noise = itu::make_hoth_noise(2 * n_half, 7, rs.fs);
            itu::set_level_dbm0(noise, -46.0);
            const itu::chain_run rr = itu::run_chain(c, itu::compliance_path(itu::room::cabin, rs), rs.hop, x, &noise);
            EXPECT_EQ(itu::rescues(c), 0u) << "fs " << rs.fs;
            const auto seg = [&](double t0, double t1) {
                return std::vector<double>(rr.out.begin() + static_cast<std::ptrdiff_t>(t0 * rs.fs),
                                           rr.out.begin() + static_cast<std::ptrdiff_t>(t1 * rs.fs));
            };
            const std::vector<double> talk  = seg(6.0, 9.5);
            const std::vector<double> quiet = seg(16.0, 19.5);

            const itu::a_weighting    aw(rs.fs);
            const std::vector<double> ta = aw.apply(talk);
            const std::vector<double> qa = aw.apply(quiet);
            const double delta = itu::level_dbov(ta.data(), ta.size()) - itu::level_dbov(qa.data(), qa.size());
            itu::measured<sample>("ComfortNoise, talk over quiet", rs, delta);
            EXPECT_LE(delta, itu::expected<sample>({{1.0, 1.0}, {1.0, 1.0}}, rs)) << "fs " << rs.fs;
            EXPECT_GE(delta, itu::expected<sample>({{-2.5, -2.5}, {-2.5, -2.5}}, rs)) << "fs " << rs.fs;

            constexpr std::size_t     nfft    = 8192;
            const std::vector<double> bt      = itu::welch_psd_db(talk, nfft);
            const std::vector<double> bq      = itu::welch_psd_db(quiet, nfft);
            const double              fmax    = std::min(8000.0, rs.fs / 2 * 0.94);
            const double              edges[] = {200, 400, 800, 1600, 3150, 6300, 8000};
            const double              mask[]  = {6, 6, 5, 3, 3, 3};
            double                    worst   = -1e9;
            for (std::size_t b = 0; b + 1 < 7; ++b) {
                if (edges[b] >= fmax) {
                    break;
                }
                const auto        k0 = static_cast<std::size_t>(edges[b] * static_cast<double>(nfft) / rs.fs);
                const std::size_t k1 =
                    std::min(bq.size() - 1, static_cast<std::size_t>(std::min(edges[b + 1], fmax)
                                                                     * static_cast<double>(nfft) / rs.fs));
                double st = 0.0;
                double sq = 0.0;
                for (std::size_t k = k0; k < k1; ++k) {
                    st += std::pow(10.0, bt[k] / 10.0);
                    sq += std::pow(10.0, bq[k] / 10.0);
                }
                const double d = 10.0 * std::log10(st / sq);
                worst          = std::max(worst, std::abs(d) - mask[b]);
                EXPECT_LE(std::abs(d), mask[b]) << "fs " << rs.fs << " band " << edges[b];
            }
            itu::measured<sample>("ComfortNoise, the worst band against the half mask", rs, worst);
        }
    }


    // P.1110 11.13 and P.1120 11.14, pumping across the far end's bursts: driving noise at -30
    // dBm0(A), 15 s of the CSS to condition, then four bursts of 2 s each followed by 2 s of quiet;
    // the span of the send's levels over the bursts and the gaps. The requirement 10 dB; the target,
    // 5, is not met in driving noise, about 3 dB of the reading the noise's own slow drift. The gate
    // 10.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-033, scope=function)
    // @relation(CAT-CANCELLER-059, scope=function)
    TYPED_TEST(itu_dynamics, NoisePumpingAcrossFarEndBursts) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            const double                pre   = 15.0;
            const auto                  n     = static_cast<std::size_t>((pre + 16.0) * rs.fs);
            std::vector<double>         noise = itu::make_driving_noise(n, 7, rs.fs);
            {
                const std::vector<double> na  = itu::a_weighting(rs.fs).apply(noise);
                const double              cur = itu::level_dbov(na.data(), na.size()) - itu::dbov_per_dbm0;
                const double              g   = std::pow(10.0, (-30.0 - cur) / 20.0);
                for (double& v : noise) {
                    v *= g;
                }
            }
            itu::css_config cc;
            cc.periods              = 90;
            cc.shaped               = true;
            std::vector<double> css = itu::make_css_at(cc, rs.fs);
            css.resize(n);
            itu::set_level_dbm0(css, -16.0);
            std::vector<double> x(n, 0.0);
            for (std::size_t i = 0; i < n; ++i) {
                const double t = static_cast<double>(i) / rs.fs;
                if (t < pre || std::fmod(t - pre, 4.0) < 2.0) {
                    x[i] = css[i];
                }
            }
            const itu::chain_run rr = itu::run_chain(c, itu::compliance_path(itu::room::cabin, rs), rs.hop, x, &noise);
            EXPECT_EQ(itu::rescues(c), 0u) << "fs " << rs.fs;

            const std::vector<double> oa      = itu::a_weighting(rs.fs).apply(rr.out);
            const auto                seg_lvl = [&](double t0, double t1) {
                return power_db(oa, static_cast<std::size_t>(t0 * rs.fs), static_cast<std::size_t>(t1 * rs.fs));
            };
            double lmax = -1e9;
            double lmin = 1e9;
            for (int k = 0; k < 4; ++k) {
                const double lb = seg_lvl(pre + k * 4.0 + 0.2, pre + k * 4.0 + 2.0);
                const double ln = seg_lvl(pre + k * 4.0 + 2.2, pre + k * 4.0 + 3.8);
                lmax            = std::max({lmax, lb, ln});
                lmin            = std::min({lmin, lb, ln});
            }
            itu::measured<sample>("NoisePumping, span", rs, lmax - lmin);
            EXPECT_LE(lmax - lmin, itu::expected<sample>({{10.0, 10.0}, {10.0, 10.0}}, rs)) << "fs " << rs.fs;
        }
    }


    // P.1110 Annex E, the closed loop's stability: the far end's reflection swept from 50 to 0 dB of
    // return loss in steps of 5, a hop's delay, the chain new at each step, the near end the CSS at
    // -1.7 dBPa. Stable, the residual finite and below 1 in each hop, at every step down to 0 dB.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-034, scope=function)
    TYPED_TEST(itu_dynamics, ClosedLoopStabilitySweep) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            const std::vector<double> path = itu::compliance_path(itu::room::cabin, rs);
            itu::css_config           cc;
            cc.periods            = 14;
            cc.shaped             = true;
            std::vector<double> v = itu::make_css_at(cc, rs.fs);
            scale_to_dbpa(v, -1.7);
            for (double erl = 50.0; erl >= -0.5; erl -= 5.0) {
                itu::compliance_dut<sample>         c(itu::chain_config<sample>(rs), rs);
                cn::closed_loop_sim<double>::config lc;
                lc.feedback_path   = path;
                lc.hop_size        = rs.hop;
                lc.forward_delay   = rs.hop;
                lc.forward_gain_db = -erl;
                lc.speaker_limit   = 4.0;
                cn::closed_loop_sim<double> sim(lc);
                bool                        howl = false;
                for (std::size_t blk = 0; blk + 1 <= v.size() / rs.hop; ++blk) {
                    const double r = sim.step(&v[blk * rs.hop], &c);
                    if (!std::isfinite(r) || r > 1.0) {
                        howl = true;
                        break;
                    }
                }
                EXPECT_FALSE(howl) << "fs " << rs.fs << " ERL " << erl;
            }
        }
    }


    /// The frames a frame at the microphone waits at most to leave the chain of hop 256 and
    /// `Partitions`: the chain's nominal latency and its largest shortfall, as the stages publish
    /// them.
    template <typename S, std::size_t Partitions>
    double chain_delay_frames(const itu::chain_numbers<S>& n) {
        using canceller_t  = catenae::canceller<S, 1, 1, 256, Partitions>;
        using suppressor_t = catenae::residual_suppressor<S, 1, 1, 256, 8>;
        const auto chain   = canceller_t{canceller_t::design_type::from_table(n.canceller)}
                           | suppressor_t{suppressor_t::design_type::from_table(n.suppressor)};
        using traits = catenae::stage_traits<decltype(chain)>;
        return static_cast<double>(chain.latency().nominal)
               + static_cast<double>(traits::max_shortfall.up) / static_cast<double>(traits::max_shortfall.down);
    }


    // P.1110's budget for the algorithmic delay, informative: 70 ms for the implementation, the
    // target half. The chain's delay is its nominal latency, the suppressor's hop, and the hop its
    // framing waits, read from what the stages publish: 10.6 ms at 48 kHz and 31.9 at 16. The gate
    // 35 ms.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-035, scope=function)
    TYPED_TEST(itu_dynamics, AlgorithmicDelayWithinBudget) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            ASSERT_EQ(rs.hop, 256u);
            const itu::chain_numbers<sample> n = itu::chain_config<sample>(rs);
            const double                     frames =
                rs.taps / rs.hop == 4 ? chain_delay_frames<sample, 4>(n) : chain_delay_frames<sample, 8>(n);
            const double ms = 1000.0 * frames / rs.fs;
            itu::measured<sample>("AlgorithmicDelay, ms", rs, ms);
            EXPECT_LE(ms, 35.0) << "fs " << rs.fs;
        }
    }

} // namespace

#endif // CATENAE_TEST_ITU_ROWS
