/// @file test_canceller_adaptation_loop.cpp
/// @brief The NLMS core's adaptation control in the closed loop: prewhitening collapses the IPC
/// the tonal loop raises, and the IPC's step scaling with the transient gate contains a burst of
/// the near end that blows up the loop without them.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_adaptation_control.cpp at c6ce7a7 (NOTICE.md), its closed-loop tests; its
// open-loop ones are test_canceller_nlms.cpp's. Each test's name and scene are MuTap's, and its
// comment gives MuTap's measured number. Built with CATENAE_TEST_CLAIMS, in
// `catenae_tests_feedback_claims`, a claim is a median over the five seed sets through the
// loudspeaker's band; built without it, in `catenae_tests_canceller`, the burst is its canary, on
// the raw room and one seed, a long check (tests/support/cancellers/loop_battery.h).

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/loop_battery.h"

#if CATENAE_TEST_CANCELLER_CLAIMS || CATENAE_TEST_CANCELLER_LONG // the claims, or the canary: a long check

namespace {

    namespace cn = catenae_test::cancellers;

    /// One seed set of the burst: each loop's worst hop RMS over the burst and the 100 hops
    /// after it, and the gated path's misalignment moved by them.
    struct burst_run {
        double ungated_rms     = 0.0;
        double gated_rms       = 0.0;
        double gated_excursion = 0.0;
    };

    /// The worst hop RMS from the burst on, and the path's misalignment moved across it, of
    /// `dut` in the loop over `path` at the bound less 6 dB, the tonal near end of set `set` raised
    /// 20 dB over hops 1500 to 1549.
    template <typename Sample, typename Dut>
    std::pair<double, double> burst_through(const std::vector<Sample>& path, unsigned set, Dut dut) {
        const double                open_msg = cn::theoretical_msg_db(path);
        cn::closed_loop_sim<Sample> sim(cn::loop_config(path, open_msg - 6.0));
        const std::vector<Sample>   v = cn::tonal_near_end<Sample>(1700 * cn::loop_hop, cn::seed_in_set(2, set));
        double                      worst_rms = 0.0;
        double                      before    = 0.0;
        std::vector<Sample>         vb(cn::loop_hop);
        for (std::size_t blk = 0; blk < 1700; ++blk) {
            const bool burst = blk >= 1500 && blk < 1550;
            for (std::size_t i = 0; i < cn::loop_hop; ++i) {
                vb[i] = static_cast<Sample>(static_cast<double>(v[blk * cn::loop_hop + i]) * (burst ? 10.0 : 1.0));
            }
            const double rms = sim.step(vb.data(), &dut);
            if (blk == 1499) {
                before = cn::misalignment_db(path, dut.path());
            }
            if (blk >= 1500 && blk < 1650 && rms > worst_rms) {
                worst_rms = rms;
            }
        }
        return {worst_rms, cn::misalignment_db(path, dut.path()) - before};
    }


    /// Set `set` of the burst through `pem_afc` at its defaults and through it gated: the step
    /// scaled by the IPC and a transient gate of 4.
    template <typename Sample>
    burst_run run_burst(const std::vector<Sample>& path, unsigned set) {
        using stage_t     = cn::pem_stage<Sample>;
        auto      numbers = cn::nlms_defaults<Sample>();
        burst_run r;
        r.ungated_rms                  = burst_through(path, set, cn::pem_dut<Sample>()).first;
        numbers.ipc_step_scaling       = true;
        numbers.transient_freeze_ratio = Sample(4);
        const auto gated               = burst_through(path, set,
                                                       cn::canceller_dut<stage_t>(stage_t{
                                             stage_t::design_type::from_table(numbers, cn::speech_numbers<Sample>())}));
        r.gated_rms                    = gated.first;
        r.gated_excursion              = gated.second;
        return r;
    }


    template <typename T>
    class canceller_adaptation_loop_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(canceller_adaptation_loop_formats,
                     formats, ); // the empty name generator: Clang asks for the third argument

#if CATENAE_TEST_CANCELLER_CLAIMS

    /// The mean IPC over hops 100 to 599 of `dut` in the tonal loop of set `set`.
    template <typename Dut>
    double mean_ipc(const std::vector<double>& path, unsigned set, Dut dut) {
        const double                open_msg = cn::theoretical_msg_db(path);
        cn::closed_loop_sim<double> sim(cn::loop_config(path, open_msg - 6.0));
        const std::vector<double>   v   = cn::tonal_near_end<double>(600 * cn::loop_hop, cn::seed_in_set(2, set));
        double                      sum = 0.0;
        for (std::size_t blk = 0; blk < 600; ++blk) {
            sim.step(&v[blk * cn::loop_hop], &dut);
            if (blk >= 100) {
                sum += static_cast<double>(dut.reading().microphones[0].ipc);
            }
        }
        return sum / 500.0;
    }


    // Prewhitening collapses the pseudo-correlation between the loop's signal and the near end that
    // biases the naive update (Gil-Cacho et al.'s headline, in the loop). MuTap measured a median
    // of 0.82 on the raw pair (0.72 to 0.87) and 0.08 prewhitened (0.05 to 0.08); this test prints
    // 0.82 and 0.06.
    // @relation(CAT-CANCELLER-036, scope=function)
    TEST(canceller_adaptation_loop, PemPrewhiteningReducesIpc) {
        const auto          path = cn::test_room<double>(true);
        std::vector<double> naive_ipc;
        std::vector<double> pem_ipc;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            naive_ipc.push_back(mean_ipc(path, set, cn::naive_dut<double>()));
            pem_ipc.push_back(mean_ipc(path, set, cn::pem_dut<double>()));
        }
        std::printf("[ canceller loop ] tonal: the mean IPC, naive, medians %.2f; pem %.2f\n", cn::median(naive_ipc),
                    cn::median(pem_ipc));
        EXPECT_GT(cn::median(naive_ipc), 0.55);
        EXPECT_LT(cn::median(pem_ipc), 0.25);
        EXPECT_GT(cn::median(naive_ipc), cn::median(pem_ipc) + 0.3);
    }

    // The claim: a burst of +20 dB over 50 hops blows up the loop ungated and the gated loop
    // contains it. MuTap's comment quotes an ungated worst hop RMS of 27,076 in double and 30,248
    // in float, gated 60.59 and 67.53, the gated path moved by 1.23 and 1.55 dB, and the gated loop
    // under 1000 in 5 of 5 sets in either format, which it printed and did not assert. Its code at
    // c6ce7a7 gives here 38,575 and 26,888 ungated, 60.59 and 65.17 gated, moved by 1.23 and 0.70 dB,
    // in 5 of 5 sets, the gated double medians MuTap's; this test, its pitch searched by transform,
    // 39,745 and 34,775, 60.59 and 65.18, moved by 1.23 and 0.90 dB, in 5 of 5 sets. The count is held
    // too.
    template <typename Sample>
    void gating_contains_near_end_burst() {
        using sample             = Sample;
        const auto          path = cn::test_room<sample>(true);
        std::vector<double> ungated;
        std::vector<double> gated;
        std::vector<double> excursion;
        unsigned            contained = 0;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            const burst_run r = run_burst(path, set);
            ungated.push_back(r.ungated_rms);
            gated.push_back(r.gated_rms);
            excursion.push_back(std::abs(r.gated_excursion));
            contained += r.gated_rms <= 1000.0 ? 1u : 0u;
        }
        const bool is_float = std::is_same<sample, float>::value;
        cn::print_values(is_float ? "burst, ungated, float, worst RMS" : "burst, ungated, double, worst RMS", ungated);
        cn::print_values(is_float ? "burst, gated, float, worst RMS" : "burst, gated, double, worst RMS", gated);
        cn::print_values(is_float ? "burst, gated, float, |excursion| dB" : "burst, gated, double, |excursion| dB",
                         excursion);
        std::printf("[ canceller loop ] burst, %s: the gated loop under 1000 in %u of %u sets\n",
                    is_float ? "float" : "double", contained, cn::claim_seed_sets);
        EXPECT_GT(cn::median(ungated), 3000.0);
        EXPECT_LT(cn::median(gated), 1000.0);
        EXPECT_LT(cn::median(gated), cn::median(ungated) / 10.0);
        EXPECT_LT(cn::median(excursion), 4.0);
        EXPECT_EQ(contained, cn::claim_seed_sets);
    }

#else // the canary

    // The canary, on the raw room, set 0, the thresholds MuTap's canary has always had. Its comment
    // quotes an ungated worst RMS of 32,551 in float and 56,318 in double, gated 26.25 and 25.02, the
    // path moved by -0.56 and +0.37 dB, measured on another host: its code at c6ce7a7 gives here
    // 64,636.26 and 59,978.95, gated 29.85 and 25.02, moved by +0.23 and +0.37, and this canary, its
    // pitch searched by transform, 68,328.57 and 65,885.71, gated 29.85 and 25.02, moved by +0.55 and
    // +0.37.
    template <typename Sample>
    void gating_contains_near_end_burst() {
        using sample      = Sample;
        const burst_run r = run_burst(cn::test_room<sample>(false), 0);
        std::printf("[ canceller loop ] burst, %s, set 0, raw room: ungated %.2f, gated %.2f, excursion %+.2f dB\n",
                    std::is_same<sample, float>::value ? "float" : "double", r.ungated_rms, r.gated_rms,
                    r.gated_excursion);
        EXPECT_GT(r.ungated_rms, 3000.0);
        EXPECT_LT(r.gated_rms, 1000.0);
        EXPECT_LT(r.gated_rms, r.ungated_rms / 10.0);
        EXPECT_LT(std::abs(r.gated_excursion), 4.0);
    }

#endif

    // The claim in the claims images, its canary in the canceller's image: each above, as
    // `gating_contains_near_end_burst`.
    // @relation(CAT-CANCELLER-037, scope=function)
    TYPED_TEST(canceller_adaptation_loop_formats, GatingContainsNearEndBurst) {
        gating_contains_near_end_burst<TypeParam>();
    }

} // namespace

#endif
