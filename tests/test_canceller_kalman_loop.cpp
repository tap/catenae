/// @file test_canceller_kalman_loop.cpp
/// @brief The Kalman core behind prewhitening in the closed loop, with no adaptation control: its
/// stable gain on the tonal near end, speech's envelope and music, and a burst it survives ungated
/// and its transient floor contains.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_fd_kalman.cpp at c6ce7a7 (NOTICE.md), its closed-loop tests; its open-loop
// ones are test_canceller.cpp's. Each test's name and scene are MuTap's, and its comment gives
// MuTap's measured number and this test's where the two differ. Built with CATENAE_TEST_CLAIMS, in
// `catenae_tests_feedback_claims`, a claim is a median over the five seed sets through the
// loudspeaker's band; built without it, in `catenae_tests_canceller`, the tonal claim is its
// canary, one seed, a long check (tests/support/cancellers/loop_battery.h).

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/loop_battery.h"

#if CATENAE_TEST_CANCELLER_CLAIMS || CATENAE_TEST_CANCELLER_LONG // the claims, or the canary: a long check

namespace {

    namespace cn = catenae_test::cancellers;

    template <typename Sample>
    auto tonal() {
        return [](std::size_t n, unsigned seed) { return cn::tonal_near_end<Sample>(n, seed); };
    }


    template <typename T>
    class canceller_kalman_loop_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(canceller_kalman_loop_formats,
                     formats, ); // the empty name generator: Clang asks for the third argument

#if CATENAE_TEST_CANCELLER_CLAIMS

    // The tonal near end with the Kalman core and no adaptation control. MuTap's comment quotes a
    // median of +7.19 dB in double (+5.00 to +11.56) and +7.19 in float (+3.12 to +10.00); its code
    // at c6ce7a7 gives here the double's and +6.25 in float (+4.06 to +8.44); this test, its pitch
    // searched by transform, the double's and +6.25 (+3.44 to +8.44), against the NLMS core's +7.95
    // and +6.50 (test_canceller_pem.cpp).
    template <typename Sample>
    void pem_adds_stable_gain_on_tonal() {
        using sample             = Sample;
        const auto          path = cn::test_room<sample>(true);
        std::vector<double> asg;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            asg.push_back(cn::asg_of(cn::kalman_pem_dut<sample>(), path, set, tonal<sample>()));
        }
        cn::print_values(
            std::is_same<sample, float>::value ? "tonal, kalman, float, ASG dB" : "tonal, kalman, double, ASG dB", asg);
        EXPECT_GT(cn::median(asg), 3.0);
    }

    // Speech's envelope: the Kalman core comes near the probe's ceiling of +25 dB. MuTap measured a
    // median of +21.56 dB (+20.31 to +24.38), against the NLMS core's +10.55.
    // @relation(CAT-CANCELLER-038, scope=function)
    TEST(canceller_kalman_loop, HugeGainOnBroadbandNearEnd) {
        const auto          path = cn::test_room<double>(true);
        std::vector<double> asg;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            asg.push_back(cn::asg_of(cn::kalman_pem_dut<double>(), path, set,
                                     [](std::size_t n, unsigned seed) { return cn::ar_near_end<double>(n, seed); }));
        }
        cn::print_values("speech envelope, kalman, ASG dB", asg);
        EXPECT_GT(cn::median(asg), 15.0);
    }

    // The music rooms where the warped predictor on the NLMS core needs its step scaled by the IPC:
    // on the Kalman core, with no adaptation control, none collapses. MuTap measured per-room
    // medians of +11.56, +13.44, +14.69, +12.50 and +10.62 dB over rooms 5 to 9 (the lowest set
    // +9.38), and the speech prewhitening +11.25 on room 9.
    // @relation(CAT-CANCELLER-039, scope=function)
    TEST(canceller_kalman_loop, RobustOnMusicAcrossRooms) {
        const auto music = [](std::size_t n, unsigned seed) { return cn::music_near_end<double>(n, seed); };
        for (const unsigned room : {5U, 6U, 7U, 8U, 9U}) {
            const auto          path = cn::test_room<double>(true, room);
            std::vector<double> asg;
            for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
                asg.push_back(cn::asg_of(cn::kalman_warped_dut<double>(), path, set, music));
            }
            cn::print_values(("music, kalman, warped, room " + std::to_string(room) + ", ASG dB").c_str(), asg);
            EXPECT_GT(cn::median(asg), 6.0) << "room " << room;
        }
        const auto          path = cn::test_room<double>(true, 9);
        std::vector<double> speech;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            speech.push_back(cn::asg_of(cn::kalman_pem_dut<double>(), path, set, music));
        }
        cn::print_values("music, kalman, speech, room 9, ASG dB", speech);
        EXPECT_GT(cn::median(speech), 5.0);
    }

    /// One seed set of the Kalman burst: the worst hop RMS over the burst and the 100 hops
    /// after it, the worst over the last 100 hops, and the path's misalignment moved from the
    /// hop before the burst to 150 hops after it.
    struct kalman_burst {
        double worst     = 0.0;
        double tail      = 0.0;
        double excursion = 0.0;
    };

    /// The tonal loop of set `set` at the bound less 6 dB over 2100 hops, the near end raised
    /// 20 dB over hops 1500 to 1549, through the Kalman canceller of transient floor `floor`.
    kalman_burst run_kalman_burst(const std::vector<double>& path, unsigned set, double floor) {
        const double                open_msg = cn::theoretical_msg_db(path);
        cn::closed_loop_sim<double> sim(cn::loop_config(path, open_msg - 6.0));
        auto                        dut = cn::kalman_pem_dut<double>(floor);
        const std::vector<double>   v   = cn::tonal_near_end<double>(2100 * cn::loop_hop, cn::seed_in_set(2, set));
        kalman_burst                r;
        double                      before = 0.0;
        std::vector<double>         vb(cn::loop_hop);
        for (std::size_t blk = 0; blk < 2100; ++blk) {
            const bool burst = blk >= 1500 && blk < 1550;
            for (std::size_t i = 0; i < cn::loop_hop; ++i) {
                vb[i] = v[blk * cn::loop_hop + i] * (burst ? 10.0 : 1.0);
            }
            const double rms = sim.step(vb.data(), &dut);
            if (blk == 1499) {
                before = cn::misalignment_db(path, dut.path());
            }
            if (blk == 1699) {
                r.excursion = cn::misalignment_db(path, dut.path()) - before;
            }
            if (blk >= 1500 && blk < 1650 && rms > r.worst) {
                r.worst = rms;
            }
            if (blk >= 2000 && rms > r.tail) {
                r.tail = rms;
            }
        }
        return r;
    }


    // The burst of +20 dB against the converged filter. Its peak ungated is chaotic, so the claim is
    // in directions: ungated the estimate survives and the loop is quiet again, and the transient
    // floor of 8 contains the hit. MuTap measured a worst RMS of 11.34 with the floor (9.32 to
    // 20.24) and a tail of 0.36, as this test does, and quotes a median tail of 0.42 ungated, one
    // set in five still ringing at 59, where its code at c6ce7a7 gives here, as this test does, 0.45
    // and none past 4.20. MuTap's README quotes an ungated excursion of about 2 dB that no test
    // measured; this one measures it, from the hop before the burst to 150 hops after it, as the
    // NLMS burst's, a median of 2.37 dB (0.70 to 8.70), and holds it under the NLMS burst's 4.
    // @relation(CAT-CANCELLER-040, scope=function)
    TEST(canceller_kalman_loop, BurstSurvivedUngatedContainedWithFloor) {
        const auto          path = cn::test_room<double>(true);
        std::vector<double> ungated_tail;
        std::vector<double> ungated_excursion; // its magnitude
        std::vector<double> floored_worst;
        std::vector<double> floored_tail;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            const kalman_burst ungated = run_kalman_burst(path, set, 0.0);
            const kalman_burst floored = run_kalman_burst(path, set, 8.0);
            ungated_tail.push_back(ungated.tail);
            ungated_excursion.push_back(std::abs(ungated.excursion));
            floored_worst.push_back(floored.worst);
            floored_tail.push_back(floored.tail);
        }
        cn::print_values("burst, kalman, ungated, tail RMS", ungated_tail);
        cn::print_values("burst, kalman, ungated, |excursion| dB", ungated_excursion);
        cn::print_values("burst, kalman, floor 8, worst RMS", floored_worst);
        cn::print_values("burst, kalman, floor 8, tail RMS", floored_tail);
        EXPECT_LT(cn::median(ungated_tail), 100.0);
        EXPECT_LT(cn::median(ungated_excursion), 4.0);
        EXPECT_LT(cn::median(floored_worst), 1000.0);
        EXPECT_LT(cn::median(floored_tail), 100.0);
    }

    // What the floor costs: it cannot tell a burst from the loop ringing up, so it holds the
    // re-convergence that buys stable gain on the tonal near end. MuTap's header quotes a cost of
    // about 2 to 6 dB that no test measured; this one measures it at the floor of 8, 6.25 dB, the
    // median falling from +7.19 to +0.94, and at the floor of 4 the feedback example turns on,
    // 8.44 dB, to -1.25, and holds each over the header's lower end.
    // @relation(CAT-CANCELLER-040, CAT-FEEDBACK-LOOP-023, scope=function)
    TEST(canceller_kalman_loop, TransientFloorCostsTonalGain) {
        const auto          path = cn::test_room<double>(true);
        std::vector<double> off;
        std::vector<double> at_4;
        std::vector<double> at_8;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            off.push_back(cn::asg_of(cn::kalman_pem_dut<double>(), path, set, tonal<double>()));
            at_4.push_back(cn::asg_of(cn::kalman_pem_dut<double>(4.0), path, set, tonal<double>()));
            at_8.push_back(cn::asg_of(cn::kalman_pem_dut<double>(8.0), path, set, tonal<double>()));
        }
        cn::print_values("tonal, kalman, floor off, ASG dB", off);
        cn::print_values("tonal, kalman, floor 4, ASG dB", at_4);
        cn::print_values("tonal, kalman, floor 8, ASG dB", at_8);
        EXPECT_GT(cn::median(off) - cn::median(at_4), 2.0);
        EXPECT_GT(cn::median(off) - cn::median(at_8), 2.0);
    }

#else // the canary

    // The canary, on the band-limited room, set 0, the threshold MuTap's canary has. MuTap's comment
    // quotes +9.69 dB in float and +11.56 in double; its code at c6ce7a7 gives here, as this canary
    // does, +6.25 and +11.56.
    template <typename Sample>
    void pem_adds_stable_gain_on_tonal() {
        using sample     = Sample;
        const double asg = cn::asg_of(cn::kalman_pem_dut<sample>(), cn::test_room<sample>(true), 0, tonal<sample>());
        std::printf("[ canceller loop ] tonal, kalman, %s, set 0: ASG %+.2f dB\n",
                    std::is_same<sample, float>::value ? "float" : "double", asg);
        EXPECT_GT(asg, 2.0);
    }

#endif

    // The claim in the claims images, its canary in the canceller's image: each above, as
    // `pem_adds_stable_gain_on_tonal`.
    // @relation(CAT-CANCELLER-038, scope=function)
    TYPED_TEST(canceller_kalman_loop_formats, PemAddsStableGainOnTonal) {
        pem_adds_stable_gain_on_tonal<TypeParam>();
    }

} // namespace

#endif
