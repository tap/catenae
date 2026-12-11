/// @file test_canceller_echo.cpp
/// @brief The canceller as an echo canceller, open loop: a near end at the far end's level kicks
/// the canceller without prewhitening past useless while the prewhitened ones hold, the gated NLMS
/// core freezes through it, the warped prewhitening wins on music, and single talk trades depth for
/// an echo return loss enhancement weighted by the far end.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_aec.cpp at c6ce7a7 (NOTICE.md). Each test's name and scene are MuTap's: block
// 64, 16 partitions over the first 1024 taps of the room at unit energy; 1500 blocks of far end
// alone (its ERLE measured over the last 400), 600 of double talk with the near end at the far
// end's level, 600 of far end alone again (the last 400 measured); the far end speech's envelope
// unless a test says otherwise. A claim's median is over MuTap's three seeds, 2, 12 and 22. Built
// with CATENAE_TEST_CLAIMS, in `catenae_tests_echo_claims`, every test runs; built without it, in
// `catenae_tests_canceller`, the single-seed tests run as they are and each median's scene at seed
// 2 is its canary, all long checks (tests/support/cancellers/battery.h). MuTap's scenario computes
// the echo in the canceller's format and catenae's in double from the same values, so a `float`
// canceller's input is MuTap's and its measured energies differ from MuTap's by a rounding.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/loop_battery.h"
#include "rooms/rir_studio.h"

#if CATENAE_TEST_CANCELLER_CLAIMS || CATENAE_TEST_CANCELLER_LONG // the claims, or the canaries: long checks

namespace {

    namespace cn = catenae_test::cancellers;

    /// The canceller's length: the room's first 21 ms.
    constexpr std::size_t echo_taps = 1024;

    template <typename S, typename Core, typename Prewhitening = catenae::no_prewhitening>
    using echo_stage = catenae::canceller<S, 1, 1, cn::loop_block, echo_taps / cn::loop_block, Core, Prewhitening>;

    /// The canceller without prewhitening, its relative regularization 0 as MuTap's baseline pins
    /// it, or `gated`: the NLMS defaults with the step scaled by the IPC and a transient gate of 4.
    cn::canceller_dut<echo_stage<double, catenae::nlms>> naive_echo(bool gated = false) {
        using stage_t = echo_stage<double, catenae::nlms>;
        catenae::canceller_numbers<double, catenae::nlms> n =
            gated ? cn::nlms_defaults<double>() : cn::naive_numbers<double>();
        n.ipc_step_scaling       = gated;
        n.transient_freeze_ratio = gated ? 4.0 : 0.0;
        return cn::canceller_dut<stage_t>(stage_t{stage_t::design_type::from_table(n)});
    }


    /// MuTap's `pem_afc` at its defaults over the room, in format S.
    template <typename S>
    cn::canceller_dut<echo_stage<S, catenae::nlms, cn::speech_whitening<S>>> pem_echo() {
        using stage_t = echo_stage<S, catenae::nlms, cn::speech_whitening<S>>;
        return cn::canceller_dut<stage_t>(
            stage_t{stage_t::design_type::from_table(cn::nlms_defaults<S>(), cn::speech_numbers<S>())});
    }


    /// The same on the Kalman core.
    template <typename S>
    cn::canceller_dut<echo_stage<S, catenae::kalman, cn::speech_whitening<S>>> kalman_echo() {
        using stage_t = echo_stage<S, catenae::kalman, cn::speech_whitening<S>>;
        return cn::canceller_dut<stage_t>(
            stage_t{stage_t::design_type::from_table(cn::kalman_defaults<S>(), cn::speech_numbers<S>())});
    }


    /// The Kalman core behind the warped prewhitening.
    cn::canceller_dut<echo_stage<double, catenae::kalman, cn::warped_whitening<double>>> warped_kalman_echo() {
        using stage_t = echo_stage<double, catenae::kalman, cn::warped_whitening<double>>;
        return cn::canceller_dut<stage_t>(
            stage_t{stage_t::design_type::from_table(cn::kalman_defaults<double>(), cn::warped_numbers<double>())});
    }


    /// The studio's first 1024 taps at unit energy, rounded to S.
    template <typename S>
    std::vector<double> studio_path() {
        std::vector<double> f(catenae_test::rooms::studio, catenae_test::rooms::studio + echo_taps);
        double              energy = 0.0;
        for (const double v : f) {
            energy += v * v;
        }
        for (double& v : f) {
            v = static_cast<double>(static_cast<S>(v / std::sqrt(energy)));
        }
        return f;
    }


    /// What the double-talk protocol measured.
    struct dt_result {
        double st_erle_db        = 0.0; ///< single talk's ERLE, the last 400 blocks converging
        double mis_converged_db  = 0.0;
        double dt_suppression_db = 0.0; ///< the true echo's suppression during double talk
        double mis_after_dt_db   = 0.0;
        double rec_erle_db       = 0.0; ///< recovery's ERLE, its last 400 blocks
        double mis_recovered_db  = 0.0;
    };

    /// The protocol of the file's comment on `path` through `dut`, seed `seed`, the near end of
    /// double talk `near_end(length, seed)`. Each phase's signals are gone before the next's are
    /// made: the M55's heap is 2 MB, and the four together are 1.7 MB in `double`.
    template <typename Dut, typename NearEnd>
    dt_result run_double_talk(const std::vector<double>& path, Dut dut, unsigned seed, NearEnd near_end) {
        cn::echo_sim sim(path, cn::loop_block);
        dt_result    out;
        {
            const std::vector<double> x1 = cn::ar_near_end<double>(1500 * cn::loop_block, seed);
            out.st_erle_db               = cn::run_aec(sim, x1, nullptr, &dut, 1100).erle_db;
            out.mis_converged_db         = cn::misalignment_db(path, dut.path());
        }
        {
            const std::vector<double> x2 = cn::ar_near_end<double>(600 * cn::loop_block, seed + 100);
            const std::vector<double> v2 = near_end(600 * cn::loop_block, seed + 200);
            out.dt_suppression_db        = cn::run_aec(sim, x2, &v2, &dut, 0).suppression_db;
            out.mis_after_dt_db          = cn::misalignment_db(path, dut.path());
        }
        const std::vector<double> x3 = cn::ar_near_end<double>(600 * cn::loop_block, seed + 300);
        out.rec_erle_db              = cn::run_aec(sim, x3, nullptr, &dut, 200).erle_db;
        out.mis_recovered_db         = cn::misalignment_db(path, dut.path());
        return out;
    }


    const auto speech_envelope = [](std::size_t n, unsigned seed) { return cn::ar_near_end<double>(n, seed); };
    const auto music           = [](std::size_t n, unsigned seed) { return cn::music_near_end<double>(n, seed); };

    /// A far end in `double`, moved where it is one already, so that it is held once.
    template <typename S>
    std::vector<double> as_double(std::vector<S> w) {
        if constexpr (std::is_same<S, double>::value) {
            return w;
        }
        else {
            return std::vector<double>(w.begin(), w.end());
        }
    }


    /// A single-talk run of `dut` on the far end x over `path`: its ERLE over the last 400 blocks
    /// and its misalignment at the end.
    template <typename Dut>
    std::pair<cn::aec_run, double> single_talk(const std::vector<double>& path, Dut dut, const std::vector<double>& x) {
        cn::echo_sim      sim(path, cn::loop_block);
        const cn::aec_run r = cn::run_aec(sim, x, nullptr, &dut, 1100);
        return {r, cn::misalignment_db(path, dut.path())};
    }


    template <typename T>
    class canceller_echo_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(canceller_echo_formats, formats, ); // the empty name generator: Clang asks for the third argument

    // White far end alone on the studio: the open loop's best-conditioned case, the NLMS core
    // behind the speech prewhitening. MuTap measured an ERLE of 25.0 to 25.7 dB and a misalignment
    // of -24.6 to -26.2.
    // @relation(CAT-CANCELLER-043, scope=function)
    TYPED_TEST(canceller_echo_formats, SingleTalkWhiteFarEndNlms) {
        using sample    = TypeParam;
        const auto path = studio_path<sample>();
        const auto r =
            single_talk(path, pem_echo<sample>(), as_double(cn::white_near_end<sample>(1500 * cn::loop_block, 2)));
        std::printf("[ canceller echo ] white, single talk, nlms, %s: ERLE %.2f dB, misalignment %+.2f dB\n",
                    std::is_same<sample, float>::value ? "float" : "double", r.first.erle_db, r.second);
        EXPECT_TRUE(r.first.finite);
        EXPECT_GT(r.first.erle_db, 20.0);
        EXPECT_LT(r.second, -20.0);
    }

    // The same on the Kalman core. MuTap measured an ERLE of 18.4 to 23.8 dB and a misalignment of
    // -20.5 to -23.8.
    // @relation(CAT-CANCELLER-043, scope=function)
    TYPED_TEST(canceller_echo_formats, SingleTalkWhiteFarEndKalman) {
        using sample    = TypeParam;
        const auto path = studio_path<sample>();
        const auto r =
            single_talk(path, kalman_echo<sample>(), as_double(cn::white_near_end<sample>(1500 * cn::loop_block, 2)));
        std::printf("[ canceller echo ] white, single talk, kalman, %s: ERLE %.2f dB, misalignment %+.2f dB\n",
                    std::is_same<sample, float>::value ? "float" : "double", r.first.erle_db, r.second);
        EXPECT_TRUE(r.first.finite);
        EXPECT_GT(r.first.erle_db, 14.0);
        EXPECT_LT(r.second, -16.0);
    }

    // The classical answer to double talk: the step scaled by the IPC and the transient gate hold
    // the NLMS core still through it, at the core's high ERLE. MuTap measured an ERLE of 39.8 dB, a
    // kick of +0.1 and a suppression of 16.2, at seed 2.
    // @relation(CAT-CANCELLER-044, scope=function)
    TEST(canceller_echo, GatedNlmsFreezesThroughDoubleTalk) {
        const dt_result r = run_double_talk(studio_path<double>(), naive_echo(true), 2, speech_envelope);
        std::printf("[ canceller echo ] double talk, gated nlms, seed 2: ERLE %.2f dB, kick %+.2f dB, "
                    "suppression %.2f dB\n",
                    r.st_erle_db, r.mis_after_dt_db - r.mis_converged_db, r.dt_suppression_db);
        EXPECT_GT(r.st_erle_db, 33.0);
        EXPECT_NEAR(r.mis_after_dt_db, r.mis_converged_db, 1.5);
        EXPECT_GT(r.dt_suppression_db, 12.0);
    }

    // The NLMS core's single-talk ERLE is the trade it makes: on a coloured far end it converges
    // where the far end has energy, deep in ERLE and shallow in misalignment, where the prewhitened
    // update converges uniformly at a lower ERLE. MuTap measured 44.3 dB against 20.0, and a
    // misalignment of -2.6 dB against -20.4, at seed 2.
    // @relation(CAT-CANCELLER-043, scope=function)
    TEST(canceller_echo, NaiveTradesUniformDepthForExcitationWeightedErle) {
        const auto                path = studio_path<double>();
        const std::vector<double> x    = cn::ar_near_end<double>(1500 * cn::loop_block, 2);
        const auto                rn   = single_talk(path, naive_echo(), x);
        const auto                rp   = single_talk(path, pem_echo<double>(), x);
        std::printf("[ canceller echo ] speech envelope, single talk: ERLE %.2f dB naive, %.2f pem; misalignment "
                    "%+.2f dB naive, %+.2f pem\n",
                    rn.first.erle_db, rp.first.erle_db, rn.second, rp.second);
        EXPECT_GT(rn.first.erle_db, rp.first.erle_db + 10.0);
        EXPECT_LT(rp.second, rn.second - 12.0);
    }

    // The Kalman core's double talk holds on synthetic rooms and the modelled one alike. MuTap
    // measured a suppression of 14.1 to 16.0 dB and a misalignment after double talk of -13.7 to
    // -14.5, at seed 2.
    // @relation(CAT-CANCELLER-042, scope=function)
    TEST(canceller_echo, KalmanHoldsAcrossRoomFamilies) {
        struct named_room {
            const char*         name;
            std::vector<double> path;
        };
        const named_room rooms[] = {
            {"synth5", cn::random_decaying_rir<double>(echo_taps, 5)},
            {"synth9", cn::random_decaying_rir<double>(echo_taps, 9)},
            {"studio", studio_path<double>()},
        };
        for (const named_room& room : rooms) {
            const dt_result r = run_double_talk(room.path, kalman_echo<double>(), 2, speech_envelope);
            std::printf("[ canceller echo ] double talk, kalman, %s, seed 2: suppression %.2f dB, misalignment "
                        "%+.2f dB after, %+.2f recovered\n",
                        room.name, r.dt_suppression_db, r.mis_after_dt_db, r.mis_recovered_db);
            EXPECT_GT(r.dt_suppression_db, 10.0) << room.name;
            EXPECT_LT(r.mis_after_dt_db, -10.0) << room.name;
            EXPECT_LT(r.mis_recovered_db, -15.0) << room.name;
        }
    }

    /// The seeds a claim's median is over, or the canary's one.
#if CATENAE_TEST_CANCELLER_CLAIMS
    const std::vector<unsigned> echo_seeds = {2U, 12U, 22U};
#else
    const std::vector<unsigned> echo_seeds = {2U};
#endif

    // The open loop's headline: double talk at 0 dB kicks the canceller without prewhitening past
    // useless, its misalignment positive, while the NLMS core behind prewhitening holds a useful
    // estimate and the Kalman core barely moves, with no adaptation control. MuTap measured medians
    // of +3.4 dB naive, -8.5 prewhitened and -13.3 on the Kalman core, the Kalman core's
    // suppression 13.4 dB and about 7 over the naive one's.
    // @relation(CAT-CANCELLER-042, scope=function)
    TEST(canceller_echo, NaiveDivergesWherePemHolds) {
        const auto          path = studio_path<double>();
        std::vector<double> naive_mis;
        std::vector<double> naive_sup;
        std::vector<double> pem_mis;
        std::vector<double> kalman_mis;
        std::vector<double> kalman_sup;
        for (const unsigned seed : echo_seeds) {
            const dt_result rn = run_double_talk(path, naive_echo(), seed, speech_envelope);
            naive_mis.push_back(rn.mis_after_dt_db);
            naive_sup.push_back(rn.dt_suppression_db);
            pem_mis.push_back(run_double_talk(path, pem_echo<double>(), seed, speech_envelope).mis_after_dt_db);
            const dt_result rk = run_double_talk(path, kalman_echo<double>(), seed, speech_envelope);
            kalman_mis.push_back(rk.mis_after_dt_db);
            kalman_sup.push_back(rk.dt_suppression_db);
        }
        cn::print_values("echo, double talk, naive, misalignment after dB", naive_mis);
        cn::print_values("echo, double talk, naive, suppression dB", naive_sup);
        cn::print_values("echo, double talk, pem, misalignment after dB", pem_mis);
        cn::print_values("echo, double talk, kalman, misalignment after dB", kalman_mis);
        cn::print_values("echo, double talk, kalman, suppression dB", kalman_sup);
        EXPECT_GT(cn::median(naive_mis), -1.0);
        EXPECT_LT(cn::median(pem_mis), -5.0);
        EXPECT_LT(cn::median(kalman_mis), -10.0);
        EXPECT_GT(cn::median(kalman_sup), 10.0);
        EXPECT_GT(cn::median(kalman_sup), cn::median(naive_sup) + 3.0);
    }

    // Music in double talk, on the Kalman core: the warped prewhitening suppresses more echo than
    // the speech prewhitening, on a synthetic room and the modelled one. MuTap measured medians of
    // 19.6 dB against 16.7 on room 9 and 17.3 against 15.2 on the studio, as this test does, and its
    // comment has the warped ahead in 18 of 18 rooms and seeds swept over six rooms, a sweep no test
    // ran; this test holds it ahead in each of the six it runs.
    // @relation(CAT-CANCELLER-045, scope=function)
    TEST(canceller_echo, WarpedPredictorImprovesMusicDoubleTalk) {
        struct named_room {
            const char*         name;
            std::vector<double> path;
        };
#if CATENAE_TEST_CANCELLER_CLAIMS
        const named_room rooms[] = {
            {"synth9", cn::random_decaying_rir<double>(echo_taps, 9)},
            {"studio", studio_path<double>()},
        };
#else
        const named_room rooms[] = {{"studio", studio_path<double>()}};
#endif
        for (const named_room& room : rooms) {
            std::vector<double> speech_sup;
            std::vector<double> warped_sup;
            std::vector<double> warped_mis;
            for (const unsigned seed : echo_seeds) {
                speech_sup.push_back(run_double_talk(room.path, kalman_echo<double>(), seed, music).dt_suppression_db);
                const dt_result rw = run_double_talk(room.path, warped_kalman_echo(), seed, music);
                warped_sup.push_back(rw.dt_suppression_db);
                warped_mis.push_back(rw.mis_after_dt_db);
                EXPECT_GT(warped_sup.back(), speech_sup.back()) << room.name << ", seed " << seed;
            }
            const std::string where = room.name;
            cn::print_values(("echo, music, speech prewhitening, " + where + ", suppression dB").c_str(), speech_sup);
            cn::print_values(("echo, music, warped prewhitening, " + where + ", suppression dB").c_str(), warped_sup);
            cn::print_values(("echo, music, warped prewhitening, " + where + ", misalignment after dB").c_str(),
                             warped_mis);
            EXPECT_GT(cn::median(warped_sup), cn::median(speech_sup) + 0.5) << room.name;
            EXPECT_GT(cn::median(warped_sup), 15.0) << room.name;
            EXPECT_LT(cn::median(warped_mis), -5.0) << room.name;
        }
    }

} // namespace

#endif
