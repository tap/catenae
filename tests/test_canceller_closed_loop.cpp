/// @file test_canceller_closed_loop.cpp
/// @brief The closed loop around a canceller without prewhitening: the loop's stable gain against
/// its two bounds, and the canceller's baseline, which adds stable gain on a white near end and
/// takes it away on a tonal one.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_closed_loop.cpp at c6ce7a7 (NOTICE.md): each test's name and scene are
// MuTap's, and its comment gives MuTap's measured number beside catenae's. Built with
// CATENAE_TEST_CLAIMS, in `catenae_tests_feedback_claims`, a claim is a median over the five seed
// sets on room 5 through the loudspeaker's band; built without it, in `catenae_tests_canceller`,
// each is its canary, one seed, a long check (tests/support/cancellers/loop_battery.h).

#include <cstddef>
#include <cstdio>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/loop_battery.h"

#if CATENAE_TEST_CANCELLER_CLAIMS || CATENAE_TEST_CANCELLER_LONG // the claims, or the canaries: long checks

namespace {

    namespace cn = catenae_test::cancellers;
    using cn::closed_loop_sim;
    using cn::loop_block;
    using cn::loop_config;
    using cn::seed_in_set;
    using cn::test_room;

    /// The naive canceller converged in the loop over `path` at `gain_db` on v, its misalignment
    /// into `misalignment` where one is asked for, its relative regularization `relative`.
    template <typename Sample>
    cn::canceller_dut<cn::naive_stage<Sample>> converge_naive(const std::vector<Sample>& path, double gain_db,
                                                              const std::vector<Sample>& v, double* misalignment,
                                                              Sample relative = Sample(0)) {
        auto dut = cn::naive_dut<Sample>(relative);
        cn::converge(dut, path, gain_db, v);
        if (misalignment != nullptr) {
            *misalignment = cn::misalignment_db(path, dut.path());
        }
        return dut;
    }


    /// The naive canceller's added stable gain on a white near end, set `set`.
    template <typename Sample>
    double naive_white_asg(const std::vector<Sample>& path, unsigned set) {
        const double              open_msg   = cn::theoretical_msg_db(path);
        const std::vector<Sample> v_converge = cn::white_near_end<Sample>(600 * loop_block, seed_in_set(2, set));
        const auto                dut        = converge_naive<Sample>(path, open_msg - 6.0, v_converge, nullptr);
        const std::vector<Sample> v_probe    = cn::white_near_end<Sample>(400 * loop_block, seed_in_set(3, set));
        return cn::measured_msg_db<Sample>(loop_config(path), &dut, v_probe, open_msg - 12.0, open_msg + 25.0, 0.5)
               - open_msg;
    }


    /// The naive canceller on a tonal near end, set `set`: its misalignment and its added stable
    /// gain, its relative regularization `relative`.
    template <typename Sample>
    std::pair<double, double> naive_tonal(const std::vector<Sample>& path, unsigned set, Sample relative = Sample(0)) {
        const double              open_msg     = cn::theoretical_msg_db(path);
        const std::vector<Sample> v_converge   = cn::tonal_near_end<Sample>(600 * loop_block, seed_in_set(2, set));
        double                    misalignment = 0.0;
        const auto dut = converge_naive<Sample>(path, open_msg - 6.0, v_converge, &misalignment, relative);
        const std::vector<Sample> v_probe = cn::tonal_near_end<Sample>(600 * loop_block, seed_in_set(3, set));
        const double              asg =
            cn::measured_msg_db<Sample>(loop_config(path), &dut, v_probe, open_msg - 15.0, open_msg + 25.0, 0.5)
            - open_msg;
        return {misalignment, asg};
    }


    template <typename T>
    class canceller_loop_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(canceller_loop_formats, formats, ); // the empty name generator: Clang asks for the third argument

#if CATENAE_TEST_CANCELLER_CLAIMS

    // The bisected stable gain of the loop open against both bounds, medians over the white probe's
    // seed sets: over the magnitude's bound by the phase condition's slack, and over the exact
    // limit, a short probe reading a slowly growing loop as stable. MuTap measured +0.79 and +0.26
    // dB.
    // @relation(CAT-CANCELLER-030, scope=function)
    TEST(canceller_loop, MeasuredOpenLoopMsgMatchesTheory) {
        const auto          path   = test_room<double>(true);
        const double        theory = cn::theoretical_msg_db(path);
        const double        exact  = cn::exact_msg_db(path, 2 * loop_block);
        std::vector<double> over_theory;
        std::vector<double> over_exact;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            const std::vector<double> v = cn::white_near_end<double>(400 * loop_block, seed_in_set(1, set));
            const double              msg =
                cn::measured_msg_db<double>(loop_config(path), nullptr, v, theory - 10.0, theory + 15.0, 0.05);
            over_theory.push_back(msg - theory);
            over_exact.push_back(msg - exact);
        }
        std::printf("[ canceller loop ] the exact limit over the magnitude's bound: %+.2f dB\n", exact - theory);
        cn::print_values("the open loop over the magnitude's bound, dB", over_theory);
        cn::print_values("the open loop over the exact limit, dB", over_exact);
        EXPECT_NEAR(cn::median(over_theory), 0.0, 3.0);
        EXPECT_GE(cn::median(over_exact), 0.0);
        EXPECT_LE(cn::median(over_exact), 1.0);
    }

    // Stable 3 dB under the exact limit and howling 3 dB over it, in every seed set: the open loop
    // is linear and time-invariant, so its margins are not chaotic.
    template <typename Sample>
    void open_loop_stable_below_msg_howls_above() {
        using sample        = Sample;
        const auto   path   = test_room<sample>(true);
        const double exact  = cn::exact_msg_db(path, 2 * loop_block);
        unsigned     stable = 0;
        unsigned     howls  = 0;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            const std::vector<sample> v = cn::white_near_end<sample>(400 * loop_block, seed_in_set(1, set));
            closed_loop_sim<sample>   below(loop_config(path, exact - 3.0));
            stable += cn::loop_howls<sample>(below, nullptr, v) ? 0u : 1u;
            closed_loop_sim<sample> above(loop_config(path, exact + 3.0));
            howls += cn::loop_howls<sample>(above, nullptr, v) ? 1u : 0u;
        }
        EXPECT_EQ(stable, cn::claim_seed_sets);
        EXPECT_EQ(howls, cn::claim_seed_sets);
    }

    // A white near end is uncorrelated with the delayed loudspeaker, so the estimate the loop gives
    // is unbiased and the canceller adds stable gain. MuTap measured a median of +7.95 dB (+4.19 to
    // +11.12), float as double.
    template <typename Sample>
    void naive_canceller_adds_stable_gain_on_white_near_end() {
        using sample             = Sample;
        const auto          path = test_room<sample>(true);
        std::vector<double> asg;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            asg.push_back(naive_white_asg(path, set));
        }
        cn::print_values(
            std::is_same<sample, float>::value ? "white, naive, float, ASG dB" : "white, naive, double, ASG dB", asg);
        EXPECT_GT(cn::median(asg), 3.0);
    }

    // The baseline: a tonal near end biases the estimate the loop gives so far that the canceller
    // takes stable gain away, its limit under the open loop's, and its path is worse than none.
    // MuTap measured an ASG of -15.00 dB, the probe's floor, in every set, as this test does, and
    // quotes a misalignment of +12.95 dB in double and +13.97 in float, where its code at c6ce7a7
    // gives here, as this test does, +16.18 and +14.15. The loop limit-cycles chaotically, so the
    // limits are bisected, not probed once.
    template <typename Sample>
    void naive_canceller_destabilizes_on_tonal_near_end() {
        using sample             = Sample;
        const auto          path = test_room<sample>(true);
        std::vector<double> mis;
        std::vector<double> asg;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            const std::pair<double, double> r = naive_tonal(path, set);
            mis.push_back(r.first);
            asg.push_back(r.second);
        }
        const bool is_float = std::is_same<sample, float>::value;
        cn::print_values(is_float ? "tonal, naive, float, misalignment dB" : "tonal, naive, double, misalignment dB",
                         mis);
        cn::print_values(is_float ? "tonal, naive, float, ASG dB" : "tonal, naive, double, ASG dB", asg);
        EXPECT_GT(cn::median(mis), 0.0);
        EXPECT_LT(cn::median(asg), -1.0);
    }

    // The NLMS core's relative regularization, on at 1e-2 by default and off in the baseline. MuTap's
    // comment quotes it softening the tonal bias on its own, an ASG of -12 dB going to -3.5, in a
    // scene it does not name; no test of MuTap's ran it. On the baseline's scene it does not move
    // the median: it lifts set 0 from the floor to -3.44 dB and set 4 to -12.50, leaves the other
    // three at the floor, and leaves every set under the bound. So this test holds what it measures:
    // no set worse, at least one lifted, none stable at the bound.
    // @relation(CAT-CANCELLER-032, scope=function)
    TEST(canceller_loop, VariableRegularizationSoftensTheTonalBias) {
        const auto          path = test_room<double>(true);
        std::vector<double> off;
        std::vector<double> on;
        unsigned            lifted = 0;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            off.push_back(naive_tonal(path, set).second);
            on.push_back(naive_tonal(path, set, 1e-2).second);
            EXPECT_GE(on.back(), off.back()) << "set " << set;
            EXPECT_LT(on.back(), 0.0) << "set " << set;
            lifted += on.back() > off.back() + 1.0 ? 1u : 0u;
        }
        cn::print_values("tonal, naive, relative regularization off, ASG dB", off);
        cn::print_values("tonal, naive, relative regularization 1e-2, ASG dB", on);
        EXPECT_GE(lifted, 1u);
    }

#else // the canaries

    // The canary, on the raw room: the band-limited room's probe 3 dB over sits 2.21 dB over its
    // limit, under the 4 dB a canary needs.
    template <typename Sample>
    void open_loop_stable_below_msg_howls_above() {
        using sample                     = Sample;
        const auto                path   = test_room<sample>(false);
        const std::vector<sample> v      = cn::white_near_end<sample>(400 * loop_block, 1);
        const double              theory = cn::theoretical_msg_db(path);
        closed_loop_sim<sample>   below(loop_config(path, theory - 3.0));
        EXPECT_FALSE(cn::loop_howls<sample>(below, nullptr, v));
        closed_loop_sim<sample> above(loop_config(path, theory + 3.0));
        EXPECT_TRUE(cn::loop_howls<sample>(above, nullptr, v));
    }

    // The canary, on the raw room: MuTap measured +7.66 dB in either format, a margin of 4.66 dB.
    template <typename Sample>
    void naive_canceller_adds_stable_gain_on_white_near_end() {
        using sample     = Sample;
        const double asg = naive_white_asg(test_room<sample>(false), 0);
        std::printf("[ canceller loop ] white, naive, %s, set 0, raw room: ASG %+.2f dB\n",
                    std::is_same<sample, float>::value ? "float" : "double", asg);
        EXPECT_GT(asg, 3.0);
    }

    // The canary, on the band-limited room, its margins wide: MuTap's comment quotes a misalignment
    // of +9.55 dB in float and +11.73 in double and an ASG of -15.00, the probe's floor; its code at
    // c6ce7a7 gives here, as this canary does, +12.15 and +17.57 and the floor.
    template <typename Sample>
    void naive_canceller_destabilizes_on_tonal_near_end() {
        using sample                      = Sample;
        const std::pair<double, double> r = naive_tonal(test_room<sample>(true), 0);
        std::printf("[ canceller loop ] tonal, naive, %s, set 0: misalignment %+.2f dB, ASG %+.2f dB\n",
                    std::is_same<sample, float>::value ? "float" : "double", r.first, r.second);
        EXPECT_GT(r.first, 0.0);
        EXPECT_LT(r.second, -1.0);
    }

#endif

    // The claim in the claims images, its canary in the canceller's image: each above, as
    // `open_loop_stable_below_msg_howls_above`.
    // @relation(CAT-CANCELLER-030, scope=function)
    TYPED_TEST(canceller_loop_formats, OpenLoopStableBelowMsgHowlsAbove) {
        open_loop_stable_below_msg_howls_above<TypeParam>();
    }

    // The claim in the claims images, its canary in the canceller's image: each above, as
    // `naive_canceller_adds_stable_gain_on_white_near_end`.
    // @relation(CAT-CANCELLER-031, scope=function)
    TYPED_TEST(canceller_loop_formats, NaiveCancellerAddsStableGainOnWhiteNearEnd) {
        naive_canceller_adds_stable_gain_on_white_near_end<TypeParam>();
    }

    // The claim in the claims images, its canary in the canceller's image: each above, as
    // `naive_canceller_destabilizes_on_tonal_near_end`.
    // @relation(CAT-CANCELLER-032, scope=function)
    TYPED_TEST(canceller_loop_formats, NaiveCancellerDestabilizesOnTonalNearEnd) {
        naive_canceller_destabilizes_on_tonal_near_end<TypeParam>();
    }

} // namespace

#endif
