/// @file test_canceller_rooms.cpp
/// @brief The modelled rooms as the closed loop's paths: their conditioning, and the stable gain the
/// Kalman and NLMS cores behind the speech prewhitening add where the path has a room's early
/// reflections.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_rir_fixtures.cpp at c6ce7a7 (NOTICE.md), over its rooms as
// tools/fixtures/make_rooms.py writes them (tests/fixtures/rooms/). Each test's name and scene are
// MuTap's: the canceller at block 64 over the room's first 1024 taps, 16 partitions, the taps
// brought to unit energy and then through the loudspeaker's band, converged 3000 blocks at the
// bound less 6 dB on speech's envelope and probed 600 blocks. Built with CATENAE_TEST_CLAIMS, in
// `catenae_tests_feedback_claims`, a claim is a median over the five seed sets; built without it,
// in `catenae_tests_canceller`, the studio on the Kalman core is its canary, one seed, a long check
// (tests/support/cancellers/loop_battery.h). The rooms' conditioning is checked in both.

#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/loop_battery.h"
#include "rooms/rir_hall.h"
#include "rooms/rir_rehearsal.h"
#include "rooms/rir_studio.h"

namespace {

    namespace cn = catenae_test::cancellers;
    namespace rm = catenae_test::rooms;

    /// The canceller's length: the room's first 21 ms, its direct sound and early reflections.
    constexpr std::size_t room_taps = 1024;

    struct room {
        const char*  name;
        const float* rir;
        std::size_t  taps;
    };

    const room modelled_rooms[] = {
        {"studio", rm::studio, rm::studio_taps},
        {"rehearsal", rm::rehearsal, rm::rehearsal_taps},
        {"hall", rm::hall, rm::hall_taps},
    };

    // The generator's contract: 4096 taps, unit energy, and the direct sound inside the guard its
    // delay was trimmed to.
    // @relation(CAT-CANCELLER-041, scope=function)
    TEST(canceller_rooms, FixturesAreConditionedAsDocumented) {
        for (const room& r : modelled_rooms) {
            EXPECT_EQ(r.taps, 4096U) << r.name;
            double      energy = 0.0;
            double      peak   = 0.0;
            std::size_t argmax = 0;
            for (std::size_t i = 0; i < r.taps; ++i) {
                const double v = static_cast<double>(r.rir[i]);
                energy += v * v;
                if (std::abs(v) > peak) {
                    peak   = std::abs(v);
                    argmax = i;
                }
            }
            EXPECT_NEAR(energy, 1.0, 1e-3) << r.name;
            EXPECT_LT(argmax, 64U) << r.name;
        }
    }

    /// The band's gain at `hertz` at 48 kHz, in dB: its three sections' product on the unit circle.
    double band_gain_db(double hertz) {
        const std::complex<double> z = std::polar(1.0, 2.0 * cn::loop_pi * hertz / 48000.0);
        std::complex<double>       h(1.0, 0.0);
        for (const cn::band_section& s : cn::loudspeaker_band_sections()) {
            const std::complex<double> zi = 1.0 / z;
            h *= (s.b0 + s.b1 * zi + s.b2 * zi * zi) / (1.0 + s.a1 * zi + s.a2 * zi * zi);
        }
        return 20.0 * std::log10(std::abs(h));
    }


    // The loudspeaker's band every closed-loop path passes through, which MuTap's register gives as
    // a fixture's description: half power at 80 Hz and at 16 kHz, flat between, and falling at 12 dB
    // an octave under 80 Hz and 24 over 16 kHz.
    // @relation(CAT-CANCELLER-041, scope=function)
    TEST(canceller_rooms, LoudspeakerBandIsItsCorners) {
        const double half = 10.0 * std::log10(0.5);
        EXPECT_NEAR(band_gain_db(80.0), half, 1e-6);
        EXPECT_NEAR(band_gain_db(16000.0), half, 1e-6);
        EXPECT_NEAR(band_gain_db(1000.0), 0.0, 0.01);
        EXPECT_LT(band_gain_db(20.0), -23.0);
        EXPECT_LT(band_gain_db(22000.0), -9.0);
    }

#if CATENAE_TEST_CANCELLER_CLAIMS || CATENAE_TEST_CANCELLER_LONG // the claims, or the canary: a long check

    template <typename Core>
    using room_stage = catenae::canceller<double, 1, 1, cn::loop_block, room_taps / cn::loop_block, Core,
                                          cn::speech_whitening<double>>;

    /// The Kalman canceller over a room at MuTap's defaults.
    cn::canceller_dut<room_stage<catenae::kalman>> kalman_room_dut() {
        using stage_t = room_stage<catenae::kalman>;
        return cn::canceller_dut<stage_t>(
            stage_t{stage_t::design_type::from_table(cn::kalman_defaults<double>(), cn::speech_numbers<double>())});
    }


    /// The room's first 1024 taps at unit energy, through the loudspeaker's band.
    std::vector<double> loop_path(const room& r) {
        std::vector<double> f(r.rir, r.rir + room_taps);
        double              energy = 0.0;
        for (const double v : f) {
            energy += v * v;
        }
        for (double& v : f) {
            v /= std::sqrt(energy);
        }
        return cn::band_limited(f);
    }


    /// `dut`'s added stable gain over `path` on speech's envelope, set `set`.
    template <typename Dut>
    double room_asg(Dut dut, const std::vector<double>& path, unsigned set) {
        const double open_msg = cn::theoretical_msg_db(path);
        cn::converge(dut, path, open_msg - 6.0,
                     cn::ar_near_end<double>(3000 * cn::loop_block, cn::seed_in_set(2, set)));
        const std::vector<double> v_probe = cn::ar_near_end<double>(600 * cn::loop_block, cn::seed_in_set(12, set));
        return cn::measured_msg_db<double>(cn::loop_config(path), &dut, v_probe, open_msg - 15.0, open_msg + 25.0, 0.5)
               - open_msg;
    }

#endif

#if CATENAE_TEST_CANCELLER_CLAIMS

    // On rooms with a real reflection structure the Kalman canceller holds the gains the synthetic
    // rooms show. MuTap measured medians of +18.12 dB on the studio and +19.38 on the rehearsal room
    // and the hall (+17.19 to +20.62 a set).
    void kalman_pem_adds_stable_gain_on_modeled_rooms() {
        for (const room& r : modelled_rooms) {
            const std::vector<double> path = loop_path(r);
            std::vector<double>       asg;
            for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
                asg.push_back(room_asg(kalman_room_dut(), path, set));
            }
            cn::print_values((std::string("speech envelope, kalman, ") + r.name + ", ASG dB").c_str(), asg);
            EXPECT_GT(cn::median(asg), 14.0) << r.name;
        }
    }

    /// The NLMS canceller over a room at MuTap's defaults.
    cn::canceller_dut<room_stage<catenae::nlms>> nlms_room_dut() {
        using stage_t = room_stage<catenae::nlms>;
        return cn::canceller_dut<stage_t>(
            stage_t{stage_t::design_type::from_table(cn::nlms_defaults<double>(), cn::speech_numbers<double>())});
    }


    // And the NLMS core's on the studio, the gap between the two the Kalman core's on a room's
    // acoustics. MuTap measured a median of +11.25 dB (+9.69 to +11.88).
    // @relation(CAT-CANCELLER-041, scope=function)
    TEST(canceller_rooms, NlmsPemAddsStableGainOnStudio) {
        const std::vector<double> path = loop_path(modelled_rooms[0]);
        std::vector<double>       asg;
        for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
            asg.push_back(room_asg(nlms_room_dut(), path, set));
        }
        cn::print_values("speech envelope, nlms, studio, ASG dB", asg);
        EXPECT_GT(cn::median(asg), 6.0);
    }

#elif CATENAE_TEST_CANCELLER_LONG // the canary

    // The canary: the Kalman canceller on the studio, set 0, at the claim's threshold.
    void kalman_pem_adds_stable_gain_on_modeled_rooms() {
        const double asg = room_asg(kalman_room_dut(), loop_path(modelled_rooms[0]), 0);
        std::printf("[ canceller loop ] speech envelope, kalman, studio, set 0: ASG %+.2f dB\n", asg);
        EXPECT_GT(asg, 14.0);
    }

#endif

#if CATENAE_TEST_CANCELLER_CLAIMS || CATENAE_TEST_CANCELLER_LONG // the claim, or the canary: a long check

    // The claim in the claims images, its canary in the canceller's image: each above, as
    // `kalman_pem_adds_stable_gain_on_modeled_rooms`.
    // @relation(CAT-CANCELLER-041, scope=function)
    TEST(canceller_rooms, KalmanPemAddsStableGainOnModeledRooms) {
        kalman_pem_adds_stable_gain_on_modeled_rooms();
    }

#endif

} // namespace
