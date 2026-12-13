/// @file test_itu_float.cpp
/// @brief The chain's headline rows in float, where a target runs them: the residual in single
/// talk, convergence, transparency in double talk, a tone held by the narrowband guard, and no leak
/// over silence.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/test_float32.cpp at c6ce7a7 (NOTICE.md), each row's scene and gate
// MuTap's: the chain's headline rows in float, the format a target runs. The chain is the canceller
// into the suppressor at their echo presets in float (tests/support/cancellers/itu_chain.h), the
// harness in double. The tone row is where float needed a design and not only a measurement: the
// constraint's projection each hop turns the null space of an on-bin tone into a walk of the weights
// driven by rounding, so the float preset holds adaptation on a concentrated reference (the
// narrowband guard), and the double preset leaves it off. MuTap's learned chain's row is not carried:
// the learned suppressor is not this milestone's. MuTap's header has the rows run on its targets, but
// its emulated selection names none of them, and a row's signals in double outgrow the M55's 2 MB
// of heap, 30 periods of the CSS at 48 kHz 4.0 MB alone; so they run on the hosted legs, as the
// other ITU rows do, at both rates. Each prints what it measured (the "[ itu float ]" lines).

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/battery.h"
#include "cancellers/itu_chain.h"

#if CATENAE_TEST_ITU_ROWS

namespace {

    namespace cn  = catenae_test::cancellers;
    namespace itu = catenae_test::cancellers::itu;

    constexpr double pi = 3.14159265358979323846;


    /// The shaped CSS of `periods` periods at -16 dBm0.
    std::vector<double> css_at(const itu::rate_setup& rs, std::size_t periods) {
        itu::css_config cc;
        cc.periods            = periods;
        cc.shaped             = true;
        std::vector<double> x = itu::make_css_at(cc, rs.fs);
        itu::set_level_dbm0(x, -16.0);
        return x;
    }


    /// A sine of 1 kHz over `seconds` at -16 dBm0.
    std::vector<double> tone_at(const itu::rate_setup& rs, double seconds) {
        std::vector<double> x(static_cast<std::size_t>(seconds * rs.fs));
        for (std::size_t i = 0; i < x.size(); ++i) {
            x[i] = std::sin(2.0 * pi * 1000.0 * static_cast<double>(i) / rs.fs);
        }
        itu::set_level_dbm0(x, -16.0);
        return x;
    }


    void printed(const char* row, const itu::rate_setup& rs, double v) {
        std::printf("[ itu float ] %s at %.0f Hz: %.2f\n", row, rs.fs, v);
    }


    // Single talk, 30 periods of the CSS: the largest A-weighted level over the last third, under
    // -70 and -79 dBm0(A) on the cabin and the studio at 48 kHz and -75 and -90 at 16.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-049, scope=function)
    TEST(itu_float, SingleTalkResidual) {
        struct row {
            itu::rate_setup rs;
            itu::room       room;
            double          gate;
            const char*     name;
        };
        const row rows[] = {
            {itu::setup_48k, itu::room::cabin, -70.0, "SingleTalkResidual, cabin"},
            {itu::setup_48k, itu::room::studio, -79.0, "SingleTalkResidual, studio"},
            {itu::setup_16k, itu::room::cabin, -75.0, "SingleTalkResidual, cabin"},
            {itu::setup_16k, itu::room::studio, -90.0, "SingleTalkResidual, studio"},
        };
        for (const row& r : rows) {
            itu::compliance_dut<float> c(itu::chain_config<float>(r.rs), r.rs);
            const itu::chain_run rr = itu::run_chain(c, itu::compliance_path(r.room, r.rs), r.rs.hop, css_at(r.rs, 30));
            const double         res = itu::max_level_dbm0a(rr.out, r.rs.fs, rr.out.size() * 2 / 3, rr.out.size());
            printed(r.name, r.rs, res);
            EXPECT_LT(res, r.gate) << "fs " << r.rs.fs << ' ' << r.name;
        }
    }


    // Convergence from reset over 16 periods of the CSS: the return loss at least 30 dB by 0.6 s and
    // 40 dB by 1.2 s.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-050, scope=function)
    TEST(itu_float, Convergence) {
        for (const itu::rate_setup& rs : {itu::setup_48k, itu::setup_16k}) {
            itu::compliance_dut<float> c(itu::chain_config<float>(rs), rs);
            const itu::chain_run       rr =
                itu::run_chain(c, itu::compliance_path(itu::room::cabin, rs), rs.hop, css_at(rs, 16));
            const itu::erl_reader erl(rr.echo, rr.out, rs.fs);
            printed("Convergence, by 0.6 s", rs, erl.by(0.6));
            printed("Convergence, by 1.2 s", rs, erl.by(1.2));
            EXPECT_GE(erl.by(0.6), 30.0) << "fs " << rs.fs;
            EXPECT_GE(erl.by(1.2), 40.0) << "fs " << rs.fs;
        }
    }


    // Transparency in double talk: 12 periods of the CSS to converge, then 8 s of the AM-FM pair,
    // each at -16 dBm0; the near end's settled A-weighted level through the chain within 3 dB of its
    // own.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-051, scope=function)
    TEST(itu_float, DoubleTalkTransparency) {
        for (const itu::rate_setup& rs : {itu::setup_48k, itu::setup_16k}) {
            const std::vector<double> xc   = css_at(rs, 12);
            const auto                n_dt = static_cast<std::size_t>(8.0 * rs.fs);
            std::vector<double>       xa   = itu::make_amfm(itu::amfm_receive_plan(), n_dt, rs.fs);
            itu::set_level_dbm0(xa, -16.0);
            std::vector<double> ns = itu::make_amfm(itu::amfm_send_plan(), n_dt, rs.fs);
            itu::set_level_dbm0(ns, -16.0);
            std::vector<double> x(xc);
            x.insert(x.end(), xa.begin(), xa.end());
            std::vector<double> v(xc.size(), 0.0);
            v.insert(v.end(), ns.begin(), ns.end());
            itu::compliance_dut<float> c(itu::chain_config<float>(rs), rs);
            const itu::chain_run rr     = itu::run_chain(c, itu::compliance_path(itu::room::cabin, rs), rs.hop, x, &v);
            const double         out_dt = itu::max_level_dbm0a(rr.out, rs.fs, xc.size() + n_dt / 2, xc.size() + n_dt);
            const double         in_dt  = itu::max_level_dbm0a(v, rs.fs, xc.size() + n_dt / 2, xc.size() + n_dt);
            printed("DoubleTalkTransparency, the send over the near end", rs, out_dt - in_dt);
            EXPECT_LT(std::abs(in_dt - out_dt), 3.0) << "fs " << rs.fs;
        }
    }


    // 30 s of a 1 kHz tone on a bin from reset, the narrowband guard on as float's preset has it: the
    // largest A-weighted level from 10 s under -100 dBm0(A) at 48 kHz and -55 at 16, where G.168's
    // line is -49.3.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-052, scope=function)
    TEST(itu_float, ToneRowWithNarrowbandGuard) {
        for (const itu::rate_setup& rs : {itu::setup_48k, itu::setup_16k}) {
            itu::compliance_dut<float> c(itu::chain_config<float>(rs), rs);
            const itu::chain_run       rr =
                itu::run_chain(c, itu::compliance_path(itu::room::cabin, rs), rs.hop, tone_at(rs, 30.0));
            const double res =
                itu::max_level_dbm0a(rr.out, rs.fs, static_cast<std::size_t>(10.0 * rs.fs), rr.out.size());
            printed("ToneRowWithNarrowbandGuard, the residual from 10 s", rs, res);
            EXPECT_LT(res, rs.native ? -100.0 : -55.0) << "fs " << rs.fs;
        }
    }


    // G.168's leak rule at 16 kHz: 12 periods of the CSS, 45 s of silence, and the same 12 periods
    // again; the residual's largest level over the last third of the second no more than 5 dB above
    // the first's.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-053, scope=function)
    TEST(itu_float, NoLeakOverSilence) {
        const itu::rate_setup&    rs = itu::setup_16k;
        const std::vector<double> x  = css_at(rs, 12);
        std::vector<double>       x2 = x;
        x2.insert(x2.end(), static_cast<std::size_t>(45.0 * rs.fs), 0.0);
        x2.insert(x2.end(), x.begin(), x.end());
        itu::compliance_dut<float> c(itu::chain_config<float>(rs), rs);
        const itu::chain_run       rr     = itu::run_chain(c, itu::compliance_path(itu::room::cabin, rs), rs.hop, x2);
        const double               before = itu::max_level_dbm0a(rr.out, rs.fs, x.size() * 2 / 3, x.size());
        const std::size_t          a0     = x.size() + static_cast<std::size_t>(45.0 * rs.fs);
        const double               after =
            itu::max_level_dbm0a(rr.out, rs.fs, a0 + x.size() * 2 / 3, std::min(rr.out.size(), a0 + x.size()));
        printed("NoLeakOverSilence, before", rs, before);
        printed("NoLeakOverSilence, after", rs, after);
        EXPECT_LE(after, before + 5.0);
    }


    /// Whether the canceller at 16 kHz in float holds its path over the last hop of 5 s of the
    /// tone, its narrowband guard at `guard`.
    bool holds_on_the_tone(float guard) {
        const itu::rate_setup& rs = itu::setup_16k;
        using stage_t             = catenae::canceller<float, 1, 1, 256, 4>;
        auto n                    = itu::chain_config<float>(rs).canceller;
        n.narrowband_guard        = guard;
        const stage_t              c{stage_t::design_type::from_table(n)};
        cn::canceller_dut<stage_t> dut(c);
        cn::echo_sim               sim(itu::compliance_path(itu::room::cabin, rs), rs.hop);
        const std::vector<double>  x = tone_at(rs, 5.0);
        std::vector<float>         before;
        for (std::size_t blk = 0; blk + 1 <= x.size() / rs.hop; ++blk) {
            if (blk + 2 == x.size() / rs.hop) {
                before = dut.path();
            }
            static_cast<void>(sim.step(&x[blk * rs.hop], nullptr, &dut));
        }
        const std::vector<float> after = dut.path();
        return before.size() == after.size()
               && std::memcmp(before.data(), after.data(), before.size() * sizeof(float)) == 0;
    }


    // The float preset's narrowband guard holds the filter on a sustained tone: at 16 kHz, 5 s of
    // the tone through the canceller alone, the path the same over the last hop; with the guard off
    // it moves.
    // @relation(CAT-CANCELLER-010, scope=function)
    TEST(itu_float, TheGuardHoldsOnASustainedTone) {
        EXPECT_GT(itu::chain_config<float>(itu::setup_16k).canceller.narrowband_guard, 0.0f);
        EXPECT_TRUE(holds_on_the_tone(itu::chain_config<float>(itu::setup_16k).canceller.narrowband_guard));
        EXPECT_FALSE(holds_on_the_tone(0.0f));
    }

} // namespace

#endif // CATENAE_TEST_ITU_ROWS
