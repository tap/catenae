/// @file test_suppressor_chain.cpp
/// @brief The canceller into the residual suppressor, MuTap's chain at its defaults: the
/// single-talk residual, double talk, convergence, comfort noise, the near end's build-up, a
/// prewhitened canceller in the chain, reset, and the notch at a hop of 8 ms.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/test_postfilter.cpp at c6ce7a7 (NOTICE.md), its tests' scenes and
// bounds. The chain is the Kalman canceller at MuTap's defaults with its echo preset's transition and
// prior (0.9998 and 10) into the suppressor at its defaults with the receive guard's 14 dB
// (tests/support/cancellers/itu_chain.h, `mutap_chain_defaults`), in double, hop 256 over the first
// 2048 taps of a room at unit energy at 48 kHz unless a test says otherwise. Each test prints what it
// measured, and its messages quote MuTap's comment, measured on another host, and what MuTap's code
// prints here (docs/sketches/cancellers/oracle/itu_rows.sh). The battery's own figures stand within
// 0.08 dB of the latter, and the studio's single talk within 0.33, a largest level over the last
// third: its CSS is converted a period at a time (`make_css_at`), and built with
// CATENAE_TEST_ITU_WHOLE_CSS, the stream converted whole as MuTap converts it, each row prints MuTap's
// code's figures but the one at 16 kHz, whose rescue reads the canceller's own explained ratio where
// MuTap's read its suppressor's and first fires otherwise. MuTap's three rows of the configuration's
// refusals, of its preset's policy and of its noexcept are the designs' and the stage contract's tests
// here (test_residual_suppressor_design.cpp, test_canceller_design.cpp, test_residual_suppressor.cpp).
// The rows run on the hosted legs, as MuTap's did.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/itu_chain.h"
#include "cancellers/loop_battery.h"

#if CATENAE_TEST_ITU_ROWS

namespace {

    namespace cn  = catenae_test::cancellers;
    namespace itu = catenae_test::cancellers::itu;

    constexpr std::size_t k_hop = 256;
    constexpr double      k_fs  = 48000.0;

    std::vector<double> cabin_path() {
        return itu::compliance_path(itu::room::cabin, itu::setup_48k);
    }

    std::vector<double> studio_path() {
        return itu::compliance_path(itu::room::studio, itu::setup_48k);
    }

    double power_db(double p) {
        return 10.0 * std::log10(p);
    }


    /// MuTap's chain at its defaults behind hops of double, at hop 256 and 2048 taps.
    template <typename Core = catenae::kalman>
    itu::compliance_dut<double, Core> chain() {
        return itu::compliance_dut<double, Core>(itu::mutap_chain_defaults<double, Core>(), itu::setup_48k);
    }


    /// The CSS of `periods` periods at -16 dBm0, shaped.
    std::vector<double> css(std::size_t periods, double rate = k_fs) {
        itu::css_config cc;
        cc.periods            = periods;
        cc.shaped             = true;
        std::vector<double> x = itu::make_css_at(cc, rate);
        itu::set_level_dbm0(x, -16.0);
        return x;
    }


    /// Single talk: 60 periods of the CSS through the path, the largest A-weighted 35 ms level of
    /// the send over its last third.
    template <typename Dut>
    double single_talk_residual(Dut& dut, const std::vector<double>& path, double rate, std::size_t h) {
        const itu::chain_run r = itu::run_chain(dut, path, h, css(60, rate));
        return itu::max_level_dbm0a(r.out, rate, r.out.size() * 2 / 3, r.out.size());
    }


    /// Double talk: converged on 30 periods of the CSS, then the AM-FM pair, the far end on the
    /// receive plan at -16 dBm0 and the near end on the send plan at `send_dbpa`, for 8 s.
    struct dt_run {
        std::vector<double> out;
        std::vector<double> x;
        std::vector<double> v;
        std::size_t         n = 0;
    };

    template <typename Dut>
    dt_run run_double_talk(Dut& dut, const std::vector<double>& path, double send_dbpa) {
        cn::echo_sim sim(path, k_hop);
        static_cast<void>(itu::run_chain_on(sim, dut, css(30)));
        dt_run r;
        r.n = static_cast<std::size_t>(8 * k_fs);
        r.x = itu::make_amfm(itu::amfm_receive_plan(), r.n, k_fs);
        itu::set_level_dbm0(r.x, -16.0);
        r.v             = itu::make_amfm(itu::amfm_send_plan(), r.n, k_fs);
        const double vg = itu::dbpa_to_rms(send_dbpa) / itu::rms_of(r.v.data(), r.v.size());
        for (double& s : r.v) {
            s *= vg;
        }
        r.out = itu::run_chain_on(sim, dut, r.x, &r.v).out;
        return r;
    }


    std::vector<double> settled_half(const std::vector<double>& s, std::size_t n) {
        return {s.begin() + static_cast<std::ptrdiff_t>(n / 2), s.begin() + static_cast<std::ptrdiff_t>(n)};
    }


    // ------------------------------------------------------------------------------ the rows

    // The echo level's margin target, under -64 dBm0(A) in single talk.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-014, scope=function)
    TEST(suppressor_chain, SingleTalkResidualKalman) {
        auto         a     = chain();
        const double cabin = single_talk_residual(a, cabin_path(), k_fs, k_hop);
        auto         b     = chain();
        const double stu   = single_talk_residual(b, studio_path(), k_fs, k_hop);
        std::printf("[ suppressor chain ] single talk, kalman: cabin %.2f, studio %.2f dBm0(A)\n", cabin, stu);
        EXPECT_LT(cabin, -72.0) << "MuTap's comment -79.9, its code here -79.65";
        EXPECT_LT(stu, -80.0) << "MuTap's comment -88.9, its code here -88.65";
    }

    // @relation(CAT-RESIDUAL-SUPPRESSOR-014, scope=function)
    TEST(suppressor_chain, SingleTalkResidualNlmsCore) {
        auto         c   = chain<catenae::nlms>();
        const double lvl = single_talk_residual(c, cabin_path(), k_fs, k_hop);
        std::printf("[ suppressor chain ] single talk, nlms: cabin %.2f dBm0(A)\n", lvl);
        EXPECT_LT(lvl, -64.0) << "MuTap's comment -65.0, its code here -64.45";
    }

    // At 16 kHz, a hop of 128 over the cabin's first 1024 taps, MuTap's defaults unscaled.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-014, scope=function)
    TEST(suppressor_chain, SingleTalkResidualAt16k) {
        const itu::rate_setup       rs{16000.0, 128, 1024, false};
        itu::compliance_dut<double> c(itu::mutap_chain_defaults<double>(), rs);
        const double lvl = single_talk_residual(c, itu::compliance_path(itu::room::cabin, rs), rs.fs, rs.hop);
        std::printf("[ suppressor chain ] single talk at 16 kHz, hop 128: cabin %.2f dBm0(A)\n", lvl);
        EXPECT_LT(lvl, -64.0) << "MuTap's comment -69.1, its code here -69.14";
    }

    // The near end's loss in double talk, its margin target 1.5 dB, the near end at -1.7 dBPa.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-015, scope=function)
    TEST(suppressor_chain, DoubleTalkSendAttenuation) {
        const auto sp = itu::amfm_send_plan();
        for (const bool cabin : {true, false}) {
            auto         c  = chain();
            const dt_run r  = run_double_talk(c, cabin ? cabin_path() : studio_path(), -1.7);
            const auto   vh = settled_half(r.v, r.n);
            const auto   oh = settled_half(r.out, r.n);
            const double atten =
                itu::comb_band_level_db(vh, sp, 0.0, k_fs) - itu::comb_band_level_db(oh, sp, 0.0, k_fs);
            std::printf("[ suppressor chain ] double talk, send attenuation: %s %.2f dB\n", cabin ? "cabin" : "studio",
                        atten);
            EXPECT_LE(atten, 1.5) << (cabin ? "cabin; MuTap's comment 1.05, its code here 1.07"
                                            : "studio; MuTap's comment 0.93, its code here 0.90");
        }
    }

    // The echo's loss in double talk in each receive band from 200 to 6950 Hz, the near end at
    // -25.7 dBPa.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-015, scope=function)
    TEST(suppressor_chain, DoubleTalkEchoLossPerBand) {
        const auto rp = itu::amfm_receive_plan();
        for (const bool cabin : {true, false}) {
            auto         c     = chain();
            const dt_run r     = run_double_talk(c, cabin ? cabin_path() : studio_path(), -25.7);
            const auto   xh    = settled_half(r.x, r.n);
            const auto   oh    = settled_half(r.out, r.n);
            double       worst = 1e9;
            double       at    = 0.0;
            for (std::size_t b = 0; b < rp.f0.size(); ++b) {
                if (rp.f0[b] < 200.0 || rp.f0[b] > 6950.0) {
                    continue;
                }
                itu::amfm_plan one;
                one.f0.push_back(rp.f0[b]);
                one.df.push_back(rp.df[b]);
                const double loss =
                    itu::comb_band_level_db(xh, one, 0.0, k_fs) - itu::comb_band_level_db(oh, one, 0.0, k_fs);
                if (loss < worst) {
                    worst = loss;
                    at    = rp.f0[b];
                }
            }
            std::printf("[ suppressor chain ] double talk, echo loss: %s worst %.2f dB at %.0f Hz\n",
                        cabin ? "cabin" : "studio", worst, at);
            EXPECT_GE(worst, cabin ? 35.0 : 33.0)
                << (cabin ? "cabin; MuTap's comment 38.0 at 6660 Hz, its code here 37.56 there"
                          : "studio; MuTap's comment 34.1 at 270 Hz, its code here 33.51 at 6660 Hz");
        }
    }

    // From cold start, the echo's return loss by 600 ms and by 1200 ms, each the best reading over
    // the CSS period before it.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-016, scope=function)
    TEST(suppressor_chain, ConvergenceFromColdStart) {
        auto                  c = chain();
        const itu::chain_run  r = itu::run_chain(c, cabin_path(), k_hop, css(15));
        const itu::erl_reader erl(r.echo, r.out, k_fs);
        std::printf("[ suppressor chain ] cold start: ERL %.2f dB by 0.6 s, %.2f by 1.2 s\n", erl.by(0.6), erl.by(1.2));
        EXPECT_GE(erl.by(0.6), 40.0) << "MuTap's comment 43.2, its code here 43.24";
        EXPECT_GE(erl.by(1.2), 46.0) << "MuTap's comment 46.9, its code here 47.76";
    }

    /// The level in dB of each band of a segment's Welch spectrum, transforms of 8192 frames.
    std::vector<double> band_levels(const std::vector<double>& s) {
        constexpr std::size_t     n       = 8192;
        const std::vector<double> psd     = itu::welch_psd_db(s, n);
        const double              edges[] = {200, 400, 800, 1600, 3150, 6300, 8000};
        std::vector<double>       bands;
        for (std::size_t b = 0; b + 1 < 7; ++b) {
            double     sum = 0.0;
            const auto k0  = static_cast<std::size_t>(edges[b] * n / k_fs);
            const auto k1  = static_cast<std::size_t>(edges[b + 1] * n / k_fs);
            for (std::size_t k = k0; k < k1; ++k) {
                sum += std::pow(10.0, psd[k] / 10.0);
            }
            bands.push_back(power_db(sum));
        }
        return bands;
    }

    // Comfort noise against the true floor: Hoth noise at -46 dBm0 at the near end, the CSS's
    // bursts at the far end for 10 s and then silence. The level within +1 and -2.5 dB, each band
    // within half P.1110's mask, and the pumping under 5 dB.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-017, scope=function)
    TEST(suppressor_chain, ComfortNoiseMatchesFloor) {
        auto                c      = chain();
        const auto          n_half = static_cast<std::size_t>(10 * k_fs);
        std::vector<double> noise  = itu::make_hoth_noise(2 * n_half, 7, k_fs);
        itu::set_level_dbm0(noise, -46.0);
        std::vector<double> x = css(28);
        x.resize(2 * n_half, 0.0);
        const itu::chain_run r   = itu::run_chain(c, cabin_path(), k_hop, x, &noise);
        const auto           seg = [&](double t0, double t1) {
            return std::vector<double>(r.out.begin() + static_cast<std::ptrdiff_t>(t0 * k_fs),
                                                 r.out.begin() + static_cast<std::ptrdiff_t>(t1 * k_fs));
        };
        const std::vector<double> talk  = seg(6.0, 9.5);
        const std::vector<double> quiet = seg(16.0, 19.5);
        const itu::a_weighting    aw(k_fs);
        const std::vector<double> ta    = aw.apply(talk);
        const std::vector<double> qa    = aw.apply(quiet);
        const double              delta = itu::level_dbov(ta.data(), ta.size()) - itu::level_dbov(qa.data(), qa.size());
        const std::vector<double> bt    = band_levels(talk);
        const std::vector<double> bq    = band_levels(quiet);
        const double              mask[] = {6.0, 6.0, 5.0, 3.0, 3.0, 3.0};
        double                    worst  = 0.0;
        for (std::size_t b = 0; b < 6; ++b) {
            worst = std::max(worst, std::abs(bt[b] - bq[b]));
            EXPECT_LE(std::abs(bt[b] - bq[b]), mask[b])
                << "band " << b << "; MuTap's comment 1.48 at worst, its code here 1.48";
        }
        const std::vector<double> tr   = itu::exp_level_meter(k_fs, 0.035).trace_dbm0(ta);
        const double              vmax = *std::max_element(tr.begin() + 1680, tr.end());
        const double              vmin = *std::min_element(tr.begin() + 1680, tr.end());
        std::printf("[ suppressor chain ] comfort noise: level %.2f dB, worst band %.2f dB, pumping %.2f dB\n", delta,
                    worst, vmax - vmin);
        EXPECT_LE(delta, 1.0) << "MuTap's comment -1.21, its code here -1.21";
        EXPECT_GE(delta, -2.5) << "MuTap's comment -1.21, its code here -1.21";
        EXPECT_LE(vmax - vmin, 5.0) << "MuTap's comment 3.4, its code here 3.42";
    }

    // A near end starting mid-way through far-end single talk reaches 3 dB of its settled send
    // level within 25 ms, read on a 5 ms meter.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-018, scope=function)
    TEST(suppressor_chain, NearEndBuildUpTime) {
        auto                      c = chain();
        const std::vector<double> x = css(30);
        itu::css_config           cd;
        cd.periods            = 30;
        cd.kind               = itu::css_kind::double_talk;
        cd.shaped             = true;
        std::vector<double> v = itu::make_css_at(cd, k_fs);
        v.resize(x.size(), 0.0);
        const double        vg = itu::dbpa_to_rms(-1.7) / itu::rms_of(v.data(), v.size() / 2);
        const std::size_t   t0 = (x.size() / k_hop * 2 / 3) * k_hop;
        std::vector<double> vv(x.size(), 0.0);
        for (std::size_t i = t0; i < x.size(); ++i) {
            vv[i] = vg * v[i - t0];
        }
        const itu::chain_run      r = itu::run_chain(c, cabin_path(), k_hop, x, &vv);
        const itu::a_weighting    aw(k_fs);
        const std::vector<double> seg =
            aw.apply(std::vector<double>(r.out.begin() + static_cast<std::ptrdiff_t>(t0) - 4800, r.out.end()));
        const std::vector<double> tr = itu::exp_level_meter(k_fs, 0.005).trace_dbm0(seg);
        ASSERT_GE(tr.size(), 4800 + static_cast<std::size_t>(2 * k_fs));
        std::vector<double> settled(tr.begin() + 4800 + static_cast<std::ptrdiff_t>(k_fs),
                                    tr.begin() + 4800 + static_cast<std::ptrdiff_t>(2 * k_fs));
        std::nth_element(settled.begin(), settled.begin() + static_cast<std::ptrdiff_t>(settled.size() / 2),
                         settled.end());
        const double target = settled[settled.size() / 2];
        std::size_t  t_hit  = tr.size();
        for (std::size_t i = 4800; i < tr.size(); ++i) {
            if (tr[i] >= target - 3.0) {
                t_hit = i - 4800;
                break;
            }
        }
        const double ms = 1000.0 * static_cast<double>(t_hit) / k_fs;
        std::printf("[ suppressor chain ] the near end's build-up %.2f ms\n", ms);
        EXPECT_LE(ms, 25.0) << "MuTap's comment 15.8, its code here 15.77";
    }

    /// A chain of the canceller and the suppressor behind hops of double, whatever its stages.
    template <typename Stage>
    class stage_dut {
      public:
        explicit stage_dut(const Stage& s)
        : m_stage(s)
        , m_memory(m_stage)
        , m_in(2 * k_hop)
        , m_out(k_hop) {}

        void process_block(const double* x, const double* y, double* e) noexcept {
            for (std::size_t i = 0; i < k_hop; ++i) {
                m_in[2 * i]     = x[i];
                m_in[2 * i + 1] = y[i];
            }
            static_cast<void>(m_stage.run(*m_memory.state, *m_memory.workspace, m_in, m_out));
            std::copy(m_out.begin(), m_out.end(), e);
        }

      private:
        Stage               m_stage;
        cn::memory<Stage>   m_memory;
        std::vector<double> m_in;
        std::vector<double> m_out;
    };


    // The canceller behind MuTap's speech prewhitening into the suppressor: a chain of two stages
    // like any other, which cancels; a test that it composes, not of a depth.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-001, scope=function)
    TEST(suppressor_chain, PrewhitenedCancellerComposes) {
        using canceller_t  = catenae::canceller<double, 1, 1, k_hop, 8, catenae::nlms, cn::speech_whitening<double>>;
        using suppressor_t = catenae::residual_suppressor<double, 1, 1, k_hop, 8>;
        auto stage =
            canceller_t{canceller_t::design_type::from_table(cn::nlms_defaults<double>(), cn::speech_numbers<double>())}
            | suppressor_t{suppressor_t::design_type::from_table(itu::mutap_chain_defaults<double>().suppressor)};
        stage_dut<decltype(stage)> d(stage);
        const itu::chain_run       r    = itu::run_chain(d, cabin_path(), k_hop, css(20));
        const std::size_t          from = r.out.size() * 2 / 3;
        const double               le   = itu::level_dbov(r.out.data() + from, r.out.size() - from);
        const double               ly   = itu::level_dbov(r.echo.data() + from, r.echo.size() - from);
        std::printf("[ suppressor chain ] prewhitened canceller: the send %.2f dB below the echo\n", ly - le);
        EXPECT_LT(le, ly - 12.0) << "MuTap's comment 16.5, its code here 23.73";
    }

    // A reset puts the chain back where it began, the comfort noise's generator too: two runs from
    // reset send the same bits.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-003, scope=function)
    TEST(suppressor_chain, ResetRestoresDeterminism) {
        auto                      c        = chain();
        const auto                run_once = [&] { return itu::run_chain(c, cabin_path(), k_hop, css(4)).out; };
        const std::vector<double> first    = run_once();
        c.reset();
        const std::vector<double> second = run_once();
        ASSERT_EQ(first.size(), second.size());
        for (std::size_t i = 0; i < first.size(); ++i) {
            ASSERT_TRUE(cn::same_bits(first[i], second[i])) << "diverged at frame " << i;
        }
    }

    // The notch at a hop of 8 ms: the CSS's voiced part is a comb of 329 Hz that a segment of 8 ms
    // resolves, and the diagonal Kalman core spreads its rank-deficient solution across the
    // partitions until its noise tracker absorbs the echo. The echo preset's novelty discount and
    // decaying prior, on only where a hop is 6 to 12 ms, close it; without them it is still there.
    // The canceller alone at 16 kHz, hop 128, 1024 taps.
    // @relation(CAT-CANCELLER-056, scope=function)
    TEST(suppressor_chain, NotchAtAHopOf8msIsClosed) {
        const itu::rate_setup          rs{16000.0, 128, 1024, false};
        const std::vector<double>      path = itu::compliance_path(itu::room::cabin, rs);
        const std::vector<double>      x    = css(12, rs.fs);
        itu::chain_numbers<double>     n    = itu::chain_config<double>(rs);
        itu::raw_canceller_dut<double> with(n, rs);
        const itu::chain_run           a = itu::run_chain(with, path, rs.hop, x);
        const itu::erl_reader          ea(a.echo, a.out, rs.fs);
        n.canceller.novelty_smoothing = 0.0;
        n.canceller.novelty_floor     = 0.0;
        n.canceller.uncertainty_decay = 1.0;
        itu::raw_canceller_dut<double> without(n, rs);
        const itu::chain_run           b = itu::run_chain(without, path, rs.hop, x);
        const itu::erl_reader          eb(b.echo, b.out, rs.fs);
        std::printf("[ suppressor chain ] hop 128 at 16 kHz: ERL %.2f dB by 0.6 s and %.2f by 3 s; without the "
                    "discount and the decay %.2f by 0.6 s\n",
                    ea.by(0.6), ea.by(3.0), eb.by(0.6));
        EXPECT_GE(ea.by(0.6), 12.0) << "MuTap's comment 15.5, its code here 15.67";
        EXPECT_GE(ea.by(3.0), 40.0) << "MuTap's comment 46.3, its code here 48.33";
        EXPECT_LE(eb.by(0.6), 15.0) << "MuTap's comment 8.9, its code here 8.76";
    }

} // namespace

#endif
