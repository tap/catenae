/// @file test_canceller_pem.cpp
/// @brief The prewhitened canceller in the closed loop: on the tonal near end where the canceller
/// without prewhitening howls it adds stable gain, and on speech's envelope, voiced speech, white
/// noise and music.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_pem_afc.cpp at c6ce7a7 (NOTICE.md): each test's name and scene are MuTap's,
// and its comment gives MuTap's measured number, then catenae's where the two differ, catenae's
// loop being MuTap's bit for bit and MuTap's comment measured on another host. Built with
// CATENAE_TEST_CLAIMS, in `catenae_tests_feedback_claims`, a claim is a median over the five seed
// sets through the loudspeaker's band; built without it, in `catenae_tests_canceller`, the tonal
// claim is its canary, one seed, a long check (tests/support/cancellers/loop_battery.h). Each scene
// converges 1500 hops at the bound less 6 dB and probes 400 (MuTap's protocol).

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
    class canceller_pem_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(canceller_pem_formats, formats, ); // the empty name generator: Clang asks for the third argument

#if CATENAE_TEST_CANCELLER_CLAIMS

    /// The warped canceller's added stable gain on `material`, set `set` of room `path`.
    template <typename Material>
    double warped_asg(const std::vector<double>& path, unsigned set, Material material) {
        return cn::asg_of(cn::warped_dut<double>(), path, set, material);
    }


    // The mirror of the baseline: where the canceller without prewhitening howls far under the open
    // loop's bound, the prewhitened one is stable there and over it, and adds stable gain. MuTap's
    // comment quotes stability at the bound less 3 dB and plus 1 in 5 of 5 sets in both formats and
    // an ASG median of +9.39 dB in double and +7.08 in float; its code at c6ce7a7 gives here the same
    // stability and medians of +7.08 in double and +8.52 in float, and this test, its pitch searched
    // by transform, the same stability and +7.95 and +6.50.
    template <typename Sample>
    void stabilizes_tonal_near_end_where_naive_howls() {
        using sample               = Sample;
        const auto          path   = cn::test_room<sample>(true);
        unsigned            minus3 = 0;
        unsigned            plus1  = 0;
        std::vector<double> asg;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            const cn::pem_run r = cn::run_pem(path, set, cn::pem_dut<sample>(), tonal<sample>());
            minus3 += r.howls_at_minus3 ? 0u : 1u;
            plus1 += r.howls_at_plus1 ? 0u : 1u;
            asg.push_back(r.asg);
        }
        const bool is_float = std::is_same<sample, float>::value;
        cn::print_values(is_float ? "tonal, pem, float, ASG dB" : "tonal, pem, double, ASG dB", asg);
        std::printf("[ canceller loop ] tonal, pem, %s: stable at -3 dB in %u sets, at +1 dB in %u\n",
                    is_float ? "float" : "double", minus3, plus1);
        EXPECT_GE(minus3, 4u);
        EXPECT_GE(plus1, 4u);
        EXPECT_GT(cn::median(asg), 3.0);
    }

    // At a fixed gain on the same material, the prewhitened estimate is clearly less biased than
    // the naive one, medians over the seeds 2, 12, 22, 32 and 42. MuTap's comment quotes +5.91 dB
    // against +13.38; its code at c6ce7a7 gives here +6.08 against +12.28, and this test, its pitch
    // searched by transform, +6.72 against +12.28.
    // @relation(CAT-CANCELLER-033, scope=function)
    TEST(canceller_pem, ReducesTonalBiasVersusNaive) {
        const auto          path     = cn::test_room<double>(true);
        const double        open_msg = cn::theoretical_msg_db(path);
        std::vector<double> pem_mis;
        std::vector<double> naive_mis;
        for (const unsigned seed : {2U, 12U, 22U, 32U, 42U}) {
            auto pem = cn::pem_dut<double>();
            cn::converge(pem, path, open_msg - 6.0, cn::tonal_near_end<double>(1500 * cn::loop_hop, seed));
            pem_mis.push_back(cn::misalignment_db(path, pem.path()));
            auto naive = cn::naive_dut<double>();
            cn::converge(naive, path, open_msg - 6.0, cn::tonal_near_end<double>(600 * cn::loop_hop, seed));
            naive_mis.push_back(cn::misalignment_db(path, naive.path()));
        }
        cn::print_values("tonal, pem, misalignment dB", pem_mis);
        cn::print_values("tonal, naive, misalignment dB", naive_mis);
        EXPECT_LT(cn::median(pem_mis), 11.0);
        EXPECT_LT(cn::median(pem_mis), cn::median(naive_mis) - 3.0);
    }

    // Speech's envelope, white noise through an all-pole filter: the case the short-term
    // predictor is for. MuTap measured an ASG median of +10.55 dB (+4.19 to +15.75).
    // @relation(CAT-CANCELLER-034, scope=function)
    TEST(canceller_pem, AddsStableGainOnSpeechEnvelopeNearEnd) {
        const auto          path = cn::test_room<double>(true);
        std::vector<double> asg;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            asg.push_back(cn::run_pem(path, set, cn::pem_dut<double>(), [](std::size_t n, unsigned seed) {
                              return cn::ar_near_end<double>(n, seed);
                          }).asg);
        }
        cn::print_values("speech envelope, pem, ASG dB", asg);
        EXPECT_GT(cn::median(asg), 4.0);
    }

    // Voiced speech, periodic in its pitch: the case the long-term stage is for, where the naive
    // canceller howls. MuTap's comment quotes stability at the bound less 3 dB in 5 of 5 sets and
    // an ASG median of +3.90 dB (+1.88 to +5.92); its code at c6ce7a7 gives here the same stability
    // and +3.03 (+1.30 to +3.61), and this test, its pitch searched by transform, the same stability
    // and +3.32 (+0.14 to +4.48).
    // @relation(CAT-CANCELLER-034, scope=function)
    TEST(canceller_pem, AddsStableGainOnVoicedNearEnd) {
        const auto          path   = cn::test_room<double>(true);
        unsigned            stable = 0;
        std::vector<double> asg;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            const cn::pem_run r = cn::run_pem(path, set, cn::pem_dut<double>(), [](std::size_t n, unsigned seed) {
                return cn::voiced_near_end<double>(n, seed, 160);
            });
            stable += r.howls_at_minus3 ? 0u : 1u;
            asg.push_back(r.asg);
        }
        cn::print_values("voiced, pem, ASG dB", asg);
        std::printf("[ canceller loop ] voiced, pem: stable at -3 dB in %u sets\n", stable);
        EXPECT_GE(stable, 4u);
        EXPECT_GT(cn::median(asg), 0.5);
    }

    // A low chord defeats both the pitch tap and a plain predictor of moderate order; the warped
    // predictor, with its step scaled by the IPC as MuTap pairs them, collapses in no room. MuTap
    // measured per-room medians of +8.12, +8.44, +7.19, +9.38 and +9.06 dB over rooms 5 to 9, the
    // lowest set +4.38 (room 8).
    // @relation(CAT-CANCELLER-035, scope=function)
    TEST(canceller_pem, WarpedPredictorRobustOnMusicAcrossRooms) {
        for (const unsigned room : {5U, 6U, 7U, 8U, 9U}) {
            const auto          path = cn::test_room<double>(true, room);
            std::vector<double> asg;
            for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
                asg.push_back(warped_asg(
                    path, set, [](std::size_t n, unsigned seed) { return cn::music_near_end<double>(n, seed); }));
            }
            cn::print_values(("music, warped, room " + std::to_string(room) + ", ASG dB").c_str(), asg);
            EXPECT_GT(cn::median(asg), 4.0) << "room " << room;
        }
    }

    // Why the warped predictor's step is scaled by the IPC: without it the warped canceller on the
    // same music howls at the probe's floor, 15 dB under the bound, in some room. MuTap's comment
    // quotes about one room in five and did not run it; this test counts the sets at the floor.
    // @relation(CAT-CANCELLER-035, scope=function)
    TEST(canceller_pem, WarpedPredictorWithoutIpcScalingCollapses) {
        unsigned at_floor = 0;
        for (const unsigned room : {5U, 6U, 7U, 8U, 9U}) {
            const auto          path = cn::test_room<double>(true, room);
            std::vector<double> asg;
            for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
                asg.push_back(cn::asg_of(cn::warped_dut<double>(false), path, set, [](std::size_t n, unsigned seed) {
                    return cn::music_near_end<double>(n, seed);
                }));
                at_floor += asg.back() <= -14.99 ? 1u : 0u;
            }
            cn::print_values(("music, warped without the IPC, room " + std::to_string(room) + ", ASG dB").c_str(), asg);
        }
        std::printf("[ canceller loop ] music, warped without the IPC: %u of 25 sets at the floor\n", at_floor);
        EXPECT_GE(at_floor, 1u);
    }

    // And the warped predictor is safe on speech's envelope, with more headroom than the speech
    // cascade there. MuTap measured an ASG median of +17.81 dB (+17.19 to +20.94).
    // @relation(CAT-CANCELLER-035, scope=function)
    TEST(canceller_pem, WarpedPredictorHandlesSpeechEnvelopeToo) {
        const auto          path = cn::test_room<double>(true);
        std::vector<double> asg;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            asg.push_back(
                warped_asg(path, set, [](std::size_t n, unsigned seed) { return cn::ar_near_end<double>(n, seed); }));
        }
        cn::print_values("speech envelope, warped, ASG dB", asg);
        EXPECT_GT(cn::median(asg), 10.0);
    }

    // No loss where the naive canceller was already fine. MuTap's header measured an ASG median of
    // +10.26 dB (+7.95 to +10.26) and its assertion's message +9.68 (the register's drift), against
    // the naive canceller's +7.95.
    // @relation(CAT-CANCELLER-034, scope=function)
    TEST(canceller_pem, MatchesNaiveOnWhiteNearEnd) {
        const auto          path = cn::test_room<double>(true);
        std::vector<double> asg;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            asg.push_back(cn::run_pem(path, set, cn::pem_dut<double>(), [](std::size_t n, unsigned seed) {
                              return cn::white_near_end<double>(n, seed);
                          }).asg);
        }
        cn::print_values("white, pem, ASG dB", asg);
        EXPECT_GT(cn::median(asg), 5.0);
    }

#else // the canary

    // The canary, on the band-limited room, set 0: MuTap's comment quotes an ASG of +5.05 dB in
    // float and +9.97 in double, stable at the bound less 3 dB and plus 1; its code at c6ce7a7 gives
    // here +8.52 and +7.08, stable at both, and this canary, its pitch searched by transform, +4.19
    // and +7.95, stable at both.
    template <typename Sample>
    void stabilizes_tonal_near_end_where_naive_howls() {
        using sample        = Sample;
        const cn::pem_run r = cn::run_pem(cn::test_room<sample>(true), 0, cn::pem_dut<sample>(), tonal<sample>());
        std::printf("[ canceller loop ] tonal, pem, %s, set 0: ASG %+.2f dB, howls at -3 dB %d, at +1 dB %d\n",
                    std::is_same<sample, float>::value ? "float" : "double", r.asg, r.howls_at_minus3 ? 1 : 0,
                    r.howls_at_plus1 ? 1 : 0);
        EXPECT_FALSE(r.howls_at_minus3);
        EXPECT_FALSE(r.howls_at_plus1);
        EXPECT_GT(r.asg, 1.0);
    }

#endif

    // The claim in the claims images, its canary in the canceller's image: each above, as
    // `stabilizes_tonal_near_end_where_naive_howls`.
    // @relation(CAT-CANCELLER-033, scope=function)
    TYPED_TEST(canceller_pem_formats, StabilizesTonalNearEndWhereNaiveHowls) {
        stabilizes_tonal_near_end_where_naive_howls<TypeParam>();
    }

} // namespace

#endif
