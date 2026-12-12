/// @file test_itu_doubletalk.cpp
/// @brief The double-talk rows of P.1110 and P.1120 on the canceller into the suppressor: the
/// send's attenuation, the echo's loss band by band and the transfer function's constancy.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/test_itu_doubletalk.cpp at c6ce7a7 (NOTICE.md), each row's scene and
// gates MuTap's, on the chain `test_itu_echo.cpp` measures (tests/support/cancellers/itu_chain.h).
// Each protocol converges the chain on 30 periods of the CSS first, then runs P.501's AM-FM pair, the
// receive and send plans' interleaved combs, so that one measurement tells the near end from the
// echo over it. The chain does nothing to the receive path, so the receive rows (the attenuation in
// double talk and its range) have no test. Each row prints what it measured at each rate (the
// "[ itu ]" lines); what MuTap's code prints here is in the design's 12.7. Built with
// CATENAE_TEST_CLAIMS a row runs at 48 and 16 kHz, its canary at the rates `required_rates()` gives.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/itu_chain.h"

#if CATENAE_TEST_ITU_ROWS

namespace {

    namespace cn  = catenae_test::cancellers;
    namespace itu = catenae_test::cancellers::itu;

    template <typename S>
    class itu_doubletalk : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(itu_doubletalk, formats, ); // the empty name generator: Clang asks for the third argument


    /// The chain converged on 30 periods of the shaped CSS at -16 dBm0, its seed `seed`.
    template <typename Dut>
    void converge_css(Dut& dut, cn::echo_sim& sim, const itu::rate_setup& rs, unsigned seed = 501) {
        itu::css_config cc;
        cc.periods            = 30;
        cc.shaped             = true;
        cc.seed               = seed;
        std::vector<double> x = itu::make_css_at(cc, rs.fs);
        itu::set_level_dbm0(x, -16.0);
        static_cast<void>(itu::run_chain_on(sim, dut, x));
    }


    /// What an AM-FM double talk sent: the far end, the near end and the send.
    struct dt_out {
        std::vector<double> x;
        std::vector<double> v;
        std::vector<double> out;
        std::size_t         n = 0;
    };


    /// 8 s of P.501's AM-FM pair, the far end at -16 dBm0 and the near end at `send_dbpa`.
    template <typename Dut>
    dt_out run_amfm_dt(Dut& dut, cn::echo_sim& sim, const itu::rate_setup& rs, double send_dbpa) {
        dt_out o;
        o.n = static_cast<std::size_t>(8 * rs.fs);
        o.x = itu::make_amfm(itu::amfm_receive_plan(), o.n, rs.fs);
        itu::set_level_dbm0(o.x, -16.0);
        o.v             = itu::make_amfm(itu::amfm_send_plan(), o.n, rs.fs);
        const double vg = itu::dbpa_to_rms(send_dbpa) / itu::rms_of(o.v.data(), o.v.size());
        for (double& s : o.v) {
            s *= vg;
        }
        itu::chain_run rr = itu::run_chain_on(sim, dut, o.x, &o.v);
        o.out             = std::move(rr.out);
        return o;
    }


    /// The second half of the first n frames, where the double talk has settled.
    std::vector<double> settled_half(const std::vector<double>& s, std::size_t n) {
        return {s.begin() + static_cast<std::ptrdiff_t>(n / 2), s.begin() + static_cast<std::ptrdiff_t>(n)};
    }


    /// The level of the send plan's one band b in `in` over its level in `out`, dB.
    double band_ratio_db(const std::vector<double>& in, const std::vector<double>& out, const itu::amfm_plan& plan,
                         std::size_t b, double fs) {
        itu::amfm_plan one;
        one.f0.push_back(plan.f0[b]);
        one.df.push_back(plan.df[b]);
        return itu::comb_band_level_db(in, one, 0.0, fs) - itu::comb_band_level_db(out, one, 0.0, fs);
    }


    // P.1110 11.12 and P.1120 11.13, the send's attenuation in double talk, integrated and band by
    // band from 200 to 6900 Hz: the near end at -1.7 dBPa, loud. The requirement 3 dB, the target
    // 1.5; the gates 1.5 integrated and 2.0 in the worst band at 48 kHz, 2.5 at 16.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-026, scope=function)
    // @relation(CAT-CANCELLER-059, scope=function)
    TYPED_TEST(itu_doubletalk, SendAttenuationDuringDoubleTalk) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            cn::echo_sim                sim(itu::compliance_path(itu::room::cabin, rs), rs.hop);
            converge_css(c, sim, rs);
            const dt_out o = run_amfm_dt(c, sim, rs, -1.7);
            EXPECT_EQ(itu::rescues(c), 0u) << "fs " << rs.fs;
            const std::vector<double> vh = settled_half(o.v, o.n);
            const std::vector<double> oh = settled_half(o.out, o.n);
            const itu::amfm_plan      sp = itu::amfm_send_plan();

            const double integ =
                itu::comb_band_level_db(vh, sp, 0.0, rs.fs) - itu::comb_band_level_db(oh, sp, 0.0, rs.fs);
            itu::measured<sample>("SendAttenuation, integrated", rs, integ);
            EXPECT_LE(integ, itu::expected<sample>({{1.5, 1.5}, {1.5, 1.5}}, rs)) << "fs " << rs.fs;

            double worst = -1e9;
            for (std::size_t b = 0; b < sp.f0.size(); ++b) {
                if (sp.f0[b] < 200.0 || sp.f0[b] > 6900.0 || sp.f0[b] > rs.fs / 2 * 0.9) {
                    continue;
                }
                worst = std::max(worst, band_ratio_db(vh, oh, sp, b, rs.fs));
            }
            itu::measured<sample>("SendAttenuation, the worst band", rs, worst);
            EXPECT_LE(worst, itu::expected<sample>({{2.0, 2.5}, {2.0, 2.5}}, rs)) << "fs " << rs.fs;
        }
    }


    // P.1110 11.12 and P.1120 11.13, the echo's loss in double talk: the near end at -25.7 dBPa, the
    // clause's quiet talker, the loss in each receive band from 200 to 6950 Hz. The requirement 27
    // dB, the target 33; the gate 33.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-027, scope=function)
    // @relation(CAT-CANCELLER-059, scope=function)
    TYPED_TEST(itu_doubletalk, EchoLossDuringDoubleTalkPerBand) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            cn::echo_sim                sim(itu::compliance_path(itu::room::cabin, rs), rs.hop);
            converge_css(c, sim, rs);
            const dt_out o = run_amfm_dt(c, sim, rs, -25.7);
            EXPECT_EQ(itu::rescues(c), 0u) << "fs " << rs.fs;
            const std::vector<double> xh    = settled_half(o.x, o.n);
            const std::vector<double> oh    = settled_half(o.out, o.n);
            const itu::amfm_plan      rp    = itu::amfm_receive_plan();
            double                    worst = 1e9;
            for (std::size_t b = 0; b < rp.f0.size(); ++b) {
                if (rp.f0[b] < 200.0 || rp.f0[b] > 6950.0 || rp.f0[b] > rs.fs / 2 * 0.9) {
                    continue;
                }
                worst = std::min(worst, band_ratio_db(xh, oh, rp, b, rs.fs));
            }
            itu::measured<sample>("EchoLossDuringDoubleTalk, the worst band", rs, worst);
            EXPECT_GE(worst, itu::expected<sample>({{33.0, 33.0}, {33.0, 33.0}}, rs)) << "fs " << rs.fs;
        }
    }


    // P.340 Table 5, behaviour 1: the send's transfer function stays the same in double talk and in
    // the near end's single talk, within 3 dB in each third-octave band (the target 1.5). The near
    // end is the double-talk CSS, the far end the single-talk CSS of another seed: with one seed the
    // two sequences correlate, and the canceller takes away near end that the far end predicts, a
    // half decibel of the simulation's. The gate 3.0.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-028, scope=function)
    TYPED_TEST(itu_doubletalk, TransferFunctionConstancy) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            cn::echo_sim                sim(itu::compliance_path(itu::room::cabin, rs), rs.hop);
            converge_css(c, sim, rs, 777);
            const std::uint32_t r0 = itu::rescues(c);

            const auto      n_half = static_cast<std::size_t>(4 * rs.fs);
            itu::css_config cd;
            cd.periods            = 30;
            cd.kind               = itu::css_kind::double_talk;
            cd.shaped             = true;
            std::vector<double> v = itu::make_css_at(cd, rs.fs);
            v.resize(2 * n_half, 0.0);
            const double vg = itu::dbpa_to_rms(-1.7) / itu::rms_of(v.data(), v.size() / 2);
            for (double& s : v) {
                s *= vg;
            }
            itu::css_config cc;
            cc.periods            = 30;
            cc.shaped             = true;
            cc.seed               = 777;
            std::vector<double> x = itu::make_css_at(cc, rs.fs);
            x.resize(2 * n_half);
            std::fill(x.begin() + static_cast<std::ptrdiff_t>(n_half), x.end(), 0.0);
            itu::set_level_dbm0(x, -16.0);
            const itu::chain_run rr = itu::run_chain_on(sim, c, x, &v);
            itu::measured<sample>("TransferFunctionConstancy, rescues converging", rs, r0);
            itu::measured<sample>("TransferFunctionConstancy, rescues in the double talk", rs, itu::rescues(c) - r0);

            const auto part = [](const std::vector<double>& s, std::size_t a, std::size_t b) {
                return std::vector<double>(s.begin() + static_cast<std::ptrdiff_t>(a),
                                           s.begin() + static_cast<std::ptrdiff_t>(b));
            };
            const double          fmax = std::min(6300.0, rs.fs / 2 * 0.7);
            const auto            one  = static_cast<std::size_t>(rs.fs);
            const itu::band_atten t_dt =
                itu::attenuation_spectrum(part(v, one, n_half), part(rr.out, one, n_half), rs.fs, 8192, 200.0, fmax);
            const itu::band_atten t_st = itu::attenuation_spectrum(
                part(v, n_half + one, 2 * n_half), part(rr.out, n_half + one, 2 * n_half), rs.fs, 8192, 200.0, fmax);
            double worst = 0.0;
            for (std::size_t i = 0; i < t_dt.f_center.size() && i < t_st.f_center.size(); ++i) {
                worst = std::max(worst, std::abs(t_dt.atten_db[i] - t_st.atten_db[i]));
            }
            itu::measured<sample>("TransferFunctionConstancy, the worst band", rs, worst);
            EXPECT_LE(worst, itu::expected<sample>({{3.0, 3.0}, {3.0, 3.0}}, rs)) << "fs " << rs.fs;
        }
    }

} // namespace

#endif // CATENAE_TEST_ITU_ROWS
