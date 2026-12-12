/// @file test_itu_echo.cpp
/// @brief The echo rows of P.1110 and P.1120 clause 11.11 on the canceller into the suppressor:
/// the terminal coupling loss, the echo's level, its stability and spectrum, convergence in quiet
/// and in noise, and a path that moves.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/test_itu_echo.cpp at c6ce7a7 (NOTICE.md), each row's scene and gates
// MuTap's. The chain is the canceller and the suppressor at their echo presets at the rate's hop
// (tests/support/cancellers/itu_chain.h, `chain_config`), in float and in double, the harness in
// double; the rooms are the cabin and the studio at unit energy, 2048 taps at 48 kHz and 1024 at 16.
// A gate is MuTap's by the format and the rate (`expected`), its requirement and its target in the
// requirement the row cites. Each row prints what it measured at each rate (the "[ itu ]" lines);
// MuTap's comments quote figures from another host and earlier code, and what its code prints here is
// in the design's 12.7 (docs/sketches/cancellers/oracle/itu_rows.sh). Built with CATENAE_TEST_CLAIMS,
// in `catenae_tests_echo_claims`, a row runs at 48 and 16 kHz; its canary, in
// `catenae_tests_suppressor`, at the rates `required_rates()` gives. The rows run on the hosted legs.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/itu_chain.h"

#if CATENAE_TEST_ITU_ROWS

namespace {

    namespace cn  = catenae_test::cancellers;
    namespace itu = catenae_test::cancellers::itu;

    template <typename S>
    class itu_echo : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(itu_echo, formats, ); // the empty name generator: Clang asks for the third argument


    /// The shaped CSS of `periods` periods at `dbm0`, at a rate.
    std::vector<double> css(std::size_t periods, double dbm0, const itu::rate_setup& rs) {
        itu::css_config cc;
        cc.periods            = periods;
        cc.shaped             = true;
        std::vector<double> x = itu::make_css_at(cc, rs.fs);
        itu::set_level_dbm0(x, dbm0);
        return x;
    }


    // P.1110 and P.1120 11.11.1, the terminal coupling loss: the CSS at -10 dBm0 as compressed
    // speech's stand-in, its first 17 s discarded, the power ratio from 100 Hz to 8 kHz. The
    // requirement 46 dB, the target 52; the gates 62 at 48 kHz and 72 at 16.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-019, scope=function)
    TYPED_TEST(itu_echo, Tcl) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            const std::vector<double>   x  = css(static_cast<std::size_t>(27.0 / 0.35), -10.0, rs);
            const itu::chain_run        rr = itu::run_chain(c, itu::compliance_path(itu::room::cabin, rs), rs.hop, x);

            const auto                from = static_cast<std::size_t>(17.0 * rs.fs);
            const std::vector<double> in_seg(x.begin() + static_cast<std::ptrdiff_t>(from),
                                             x.begin() + static_cast<std::ptrdiff_t>(rr.out.size()));
            const std::vector<double> out_seg(rr.out.begin() + static_cast<std::ptrdiff_t>(from), rr.out.end());
            constexpr std::size_t     nfft = 8192;
            const std::vector<double> pin  = itu::welch_psd_db(in_seg, nfft);
            const std::vector<double> pout = itu::welch_psd_db(out_seg, nfft);
            const auto                k0   = static_cast<std::size_t>(100.0 * static_cast<double>(nfft) / rs.fs);
            const std::size_t         k1 =
                std::min(pout.size() - 1, static_cast<std::size_t>(8000.0 * static_cast<double>(nfft) / rs.fs));
            double sr = 0.0;
            double so = 0.0;
            for (std::size_t k = k0; k < k1; ++k) {
                sr += std::pow(10.0, pin[k] / 10.0);
                so += std::pow(10.0, pout[k] / 10.0);
            }
            const double tcl = 10.0 * std::log10(sr / so);
            itu::measured<sample>("Tcl", rs, tcl);
            EXPECT_GE(tcl, itu::expected<sample>({{62.0, 72.0}, {62.0, 72.0}}, rs)) << "fs " << rs.fs;
        }
    }


    // P.1120 11.11.2, the echo's level: single talk, the largest A-weighted 35 ms level over the
    // last third of 40 periods. The requirement -58 dBm0(A), the target -64; the gates -70 and -78
    // on the cabin, -80 and -90 on the studio.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-020, scope=function)
    TYPED_TEST(itu_echo, EchoLevel) {
        using sample = TypeParam;
        const itu::prec_gate gate_cabin{{-70.0, -78.0}, {-70.0, -78.0}};
        const itu::prec_gate gate_studio{{-80.0, -90.0}, {-80.0, -90.0}};
        for (const itu::rate_setup& rs : itu::required_rates()) {
            for (const itu::room r : {itu::room::cabin, itu::room::studio}) {
                itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
                const itu::chain_run rr  = itu::run_chain(c, itu::compliance_path(r, rs), rs.hop, css(40, -16.0, rs));
                const double         lvl = itu::max_level_dbm0a(rr.out, rs.fs, rr.out.size() * 2 / 3, rr.out.size());
                itu::measured<sample>(r == itu::room::cabin ? "EchoLevel, cabin" : "EchoLevel, studio", rs, lvl);
                EXPECT_LT(lvl, itu::expected<sample>(r == itu::room::cabin ? gate_cabin : gate_studio, rs))
                    << "fs " << rs.fs << " room " << (r == itu::room::cabin ? "cabin" : "studio");
            }
        }
    }


    // P.1110 11.11.2, the echo's stability: converged at -16 dBm0, then 16 periods at -5, -16 and
    // -25 dBm0, the return loss read each period from 1.75 s may not move more than 6 dB, the target
    // 3. The gates 3.0 and 4.5 dB in double; in float 4.0 and 5.0, where the reading at 48 kHz is the
    // float transform's rounding against the target (MuTap measured 2.72 to 3.57 over twelve seeds of
    // a one-ulp perturbation).
    // @relation(CAT-RESIDUAL-SUPPRESSOR-021, scope=function)
    TYPED_TEST(itu_echo, EchoStability) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            cn::echo_sim                sim(itu::compliance_path(itu::room::cabin, rs), rs.hop);
            static_cast<void>(itu::run_chain_on(sim, c, css(30, -16.0, rs)));
            double worst = 0.0;
            for (const double lvl : {-5.0, -16.0, -25.0}) {
                const itu::chain_run  rr = itu::run_chain_on(sim, c, css(16, lvl, rs));
                const itu::erl_reader erl(rr.echo, rr.out, rs.fs);
                double                amax = -1e9;
                double                amin = 1e9;
                for (double t = 1.75; t <= static_cast<double>(rr.out.size()) / rs.fs; t += 0.35) {
                    const double a = erl.by(t);
                    amax           = std::max(amax, a);
                    amin           = std::min(amin, a);
                }
                worst = std::max(worst, amax - amin);
                EXPECT_LE(amax - amin, itu::expected<sample>({{3.0, 4.5}, {4.0, 5.0}}, rs))
                    << "fs " << rs.fs << " level " << lvl;
            }
            itu::measured<sample>("EchoStability, worst of the levels", rs, worst);
        }
    }


    // P.1110 and P.1120 11.11.3, the echo's spectrum: the attenuation in third-octave bands over
    // the last four periods of 30, at least 6 dB above the wideband mask in every band.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-022, scope=function)
    TYPED_TEST(itu_echo, EchoSpectral) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            const itu::chain_run        rr =
                itu::run_chain(c, itu::compliance_path(itu::room::cabin, rs), rs.hop, css(30, -16.0, rs));
            const std::size_t         from = rr.out.size() - static_cast<std::size_t>(4 * 0.35 * rs.fs);
            const std::vector<double> ref(rr.echo.begin() + static_cast<std::ptrdiff_t>(from), rr.echo.end());
            const std::vector<double> out(rr.out.begin() + static_cast<std::ptrdiff_t>(from), rr.out.end());
            const itu::band_atten     sp =
                itu::attenuation_spectrum(ref, out, rs.fs, 8192, 100.0, std::min(8000.0, rs.fs / 2 * 0.94));
            const itu::freq_mask mask{{100, 1300, 3450, 5200, 7500, 8000}, {41, 41, 46, 46, 37, 37}};
            double               worst_margin = 1e9;
            for (std::size_t i = 0; i < sp.f_center.size(); ++i) {
                worst_margin = std::min(worst_margin, sp.atten_db[i] - mask.at(sp.f_center[i]));
                EXPECT_GE(sp.atten_db[i], mask.at(sp.f_center[i]) + 6.0)
                    << "fs " << rs.fs << " band " << sp.f_center[i] << " Hz";
            }
            itu::measured<sample>("EchoSpectral, the worst margin over the mask", rs, worst_margin);
        }
    }


    // P.1110 and P.1120 11.11.4, convergence in quiet: the return loss from reset over 12 periods.
    // The requirement 40 dB by 1.2 s, the targets 40 by 0.6 s and 46 by 1.2; the gates 32 by 0.6 s,
    // and 46 by 1.2 s at 48 kHz and 44.5 at 16. The suppressor's low band, certified over 0.3 s,
    // misses the target at 0.6 s at both rates.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-023, scope=function)
    TYPED_TEST(itu_echo, ConvergenceQuiet) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            const itu::chain_run        rr =
                itu::run_chain(c, itu::compliance_path(itu::room::cabin, rs), rs.hop, css(12, -16.0, rs));
            const itu::erl_reader erl(rr.echo, rr.out, rs.fs);
            itu::measured<sample>("ConvergenceQuiet, by 0.6 s", rs, erl.by(0.6));
            itu::measured<sample>("ConvergenceQuiet, by 1.2 s", rs, erl.by(1.2));
            EXPECT_GE(erl.by(0.6), itu::expected<sample>({{32.0, 32.0}, {32.0, 32.0}}, rs)) << "fs " << rs.fs;
            EXPECT_GE(erl.by(1.2), itu::expected<sample>({{46.0, 44.5}, {46.0, 44.5}}, rs)) << "fs " << rs.fs;
        }
    }


    // The canceller's latch and the suppressor's are separate: each certifies convergence once its
    // own explained ratio has held above 0.9 for 20 hops, the canceller's over its hop and the
    // suppressor's over its window. Converging from reset on the cabin, each latches within the
    // first second; the row prints when each did.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-054, scope=function)
    TYPED_TEST(itu_echo, TheTwoLatches) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            cn::echo_sim                sim(itu::compliance_path(itu::room::cabin, rs), rs.hop);
            const std::vector<double>   x          = css(12, -16.0, rs);
            std::size_t                 canceller  = 0;
            std::size_t                 suppressor = 0;
            for (std::size_t h = 0; h < x.size() / rs.hop; ++h) {
                static_cast<void>(sim.step(&x[h * rs.hop], nullptr, &c));
                if (canceller == 0 && c.canceller_reading().microphones[0].latched) {
                    canceller = h + 1;
                }
                if (suppressor == 0 && c.suppressor_reading().microphones[0].latched) {
                    suppressor = h + 1;
                }
            }
            const auto ms = [&rs](std::size_t hops) { return 1000.0 * static_cast<double>(hops * rs.hop) / rs.fs; };
            itu::measured<sample>("TheTwoLatches, the canceller's, ms", rs, ms(canceller));
            itu::measured<sample>("TheTwoLatches, the suppressor's, ms", rs, ms(suppressor));
            EXPECT_GT(canceller, 0u) << "fs " << rs.fs;
            EXPECT_GT(suppressor, 0u) << "fs " << rs.fs;
            EXPECT_LE(ms(canceller), 1000.0) << "fs " << rs.fs;
            EXPECT_LE(ms(suppressor), 1000.0) << "fs " << rs.fs;
        }
    }


    // P.1110 and P.1120 11.11.5, convergence in noise: 2 s of driving noise at -30 dBm0(A), then the
    // CSS over it. The send's A-weighted 35 ms level, against its largest in the second before the
    // far end starts: at most 10 dB above it from 100 ms, and at most it by 750 ms (the target) and
    // by 1500 ms (the requirement).
    // @relation(CAT-RESIDUAL-SUPPRESSOR-024, scope=function)
    // @relation(CAT-CANCELLER-059, scope=function)
    TYPED_TEST(itu_echo, ConvergenceNoise) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            const auto                  pre = static_cast<std::size_t>(2.0 * rs.fs);
            const std::vector<double>   far = css(12, -16.0, rs);
            std::vector<double>         x(pre, 0.0);
            x.insert(x.end(), far.begin(), far.end());
            std::vector<double> noise = itu::make_driving_noise(x.size(), 7, rs.fs);
            {
                const itu::a_weighting    aw(rs.fs);
                const std::vector<double> na  = aw.apply(noise);
                const double              cur = itu::level_dbov(na.data(), na.size()) - itu::dbov_per_dbm0;
                const double              g   = std::pow(10.0, (-30.0 - cur) / 20.0);
                for (double& v : noise) {
                    v *= g;
                }
            }
            const itu::chain_run rr = itu::run_chain(c, itu::compliance_path(itu::room::cabin, rs), rs.hop, x, &noise);
            EXPECT_EQ(itu::rescues(c), 0u) << "fs " << rs.fs;
            const std::vector<double> tr  = itu::level_trace_dbm0a(rr.out, rs.fs);
            const double              ref = itu::max_in(tr, rs.fs, 1.0, 2.0);
            itu::measured<sample>("ConvergenceNoise, at 100 ms over the reference", rs,
                                  itu::max_in(tr, rs.fs, 2.1, 2.2) - ref);
            itu::measured<sample>("ConvergenceNoise, by 750 ms", rs, itu::max_in(tr, rs.fs, 2.75, 3.0) - ref);
            itu::measured<sample>("ConvergenceNoise, by 1500 ms", rs, itu::max_in(tr, rs.fs, 3.5, 4.0) - ref);
            EXPECT_LE(itu::max_in(tr, rs.fs, 2.1, 2.2), ref + 10.0) << "fs " << rs.fs;
            EXPECT_LE(itu::max_in(tr, rs.fs, 2.75, 3.0), ref) << "fs " << rs.fs;
            EXPECT_LE(itu::max_in(tr, rs.fs, 3.5, 4.0), ref) << "fs " << rs.fs;
        }
    }


    // P.1110 11.11.6 and 7 and P.1120 11.11.6, a path that varies: converged on 30 periods, then
    // the path grows a reflection 30 dB down whose delay sweeps 27 cm at 15 rpm, for 20 periods. The
    // largest A-weighted level over the last two thirds: the requirement -52 dBm0(A), the target
    // -58; the gates -58 at 48 kHz and -54 at 16.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-025, scope=function)
    TYPED_TEST(itu_echo, TimeVariantPath) {
        using sample = TypeParam;
        for (const itu::rate_setup& rs : itu::required_rates()) {
            itu::compliance_dut<sample> c(itu::chain_config<sample>(rs), rs);
            const std::vector<double>   base = itu::compliance_path(itu::room::cabin, rs);
            cn::echo_sim                sim(base, rs.hop);
            static_cast<void>(itu::run_chain_on(sim, c, css(30, -16.0, rs)));

            itu::moving_reflector refl;
            refl.base                    = base;
            refl.fs                      = rs.fs;
            refl.tap_gain                = 0.03;
            const std::vector<double> xm = css(20, -16.0, rs);
            std::vector<double>       out;
            std::vector<double>       p2(base);
            for (std::size_t blk = 0; blk + 1 <= xm.size() / rs.hop; ++blk) {
                refl.fill(static_cast<double>(blk * rs.hop) / rs.fs, p2);
                sim.set_path(p2);
                static_cast<void>(sim.step(&xm[blk * rs.hop], nullptr, &c));
                out.insert(out.end(), sim.error_hop().begin(), sim.error_hop().end());
            }
            const double lvl = itu::max_level_dbm0a(out, rs.fs, out.size() / 3, out.size());
            itu::measured<sample>("TimeVariantPath", rs, lvl);
            EXPECT_LT(lvl, itu::expected<sample>({{-58.0, -54.0}, {-58.0, -54.0}}, rs)) << "fs " << rs.fs;
        }
    }

} // namespace

#endif
