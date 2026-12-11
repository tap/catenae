/// @file test_async_tones.cpp
/// @brief The asynchronous converter's quality on its own output, across the band: sines at 6, 12
/// and 19.5 kHz and at a 16 kHz rate, and a pink comb of 24 tones, each through two clocks 200 ppm
/// apart, measured by the battery's instruments (catenae_test/analysis.h).
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's async/tests/test_quality.cpp, test_quality_16k.cpp,
// test_program.cpp and test_fixed_point.cpp at 4496888: its scenario (tests/test_async_signal.h)
// and its floors, which sit 4 to 7 dB under what its own converter measured. The 997 Hz point is
// tests/test_async_quality.h's. Above it the residual is the blend between adjacent rows of the
// bank, which falls 12 dB for each doubling of the phases and rises 12 dB an octave.
//
// Each of those runs is 40 s of audio a frame at a time (the quiet stage forgets its acquisition
// only then), so the emulated legs leave them to the hosted ones, as they leave
// async_reference's quality: the arithmetic is every target's. What the emulated legs run is
// SampleRateTap's own gate for them, a 4 s run in q15 (QuickQuality.Q15Tone997, test_hardening.cpp).

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/async.h"
#include "catenae/async_bank.h"
#include "catenae/async_servo.h"
#include "catenae/sample_format.h"
#include "catenae_test/analysis.h"
#include "test_async_signal.h"

namespace {

    namespace sig = catenae_test::async_signal;
    namespace an  = catenae_test::analysis;

    constexpr double k_ppm = 200.0;

    // The gate every leg runs: a 997 Hz sine at half scale in q15 through 8-frame pushes and pulls
    // at +200 ppm, the last half second of 4 s. The converter is tracking, not yet quiet, and whole
    // buffers beat against each other, so the estimate moves and the residual is its modulation:
    // far under q15's own floor (tests/test_async_quality.h), far above what a wrong row, a wrap or
    // a channel out of place would leave (under 10 dB). SampleRateTap's floor: 35 dB.
    // @relation(CAT-ASYNC-006, scope=function)
    TEST(async_tones, AShortRunInQ15HoldsItsGate) {
        using link = catenae::async<catenae::q15, 1, 256, 48, 8, catenae::async_balanced>;
        const link          j{};
        constexpr double    rate  = 48000.0;
        const double        ratio = 1.0 + k_ppm * 1e-6;
        const double        nu    = 997.0 / rate;
        sig::link<link>     l(j, sig::pacing{rate * ratio, rate, 8, 8});
        std::vector<double> tail;
        tail.reserve(24016);
        l.run(
            4.0,
            [nu](std::uint64_t i, std::size_t) { return 0.5 * std::sin(2.0 * sig::pi * nu * static_cast<double>(i)); },
            [&](const std::int16_t* out, std::size_t frames, std::size_t, double t) {
                if (t >= 3.5) {
                    for (std::size_t n = 0; n < frames; ++n) {
                        tail.push_back(sig::from_storage<catenae::q15>(out[n]));
                    }
                }
            });
        EXPECT_EQ(l.report().underruns, 0u);
        const an::sine_fit fit = an::fit_sine_tracked(tail, nu * ratio);
        std::printf("[ measured ] 997 Hz in q15, 8-frame blocks, +200 ppm, 4 s: %.2f dB, the estimate %+.1f ppm\n",
                    an::snr_db(fit), static_cast<double>(l.report().ppm));
        EXPECT_NEAR(fit.amplitude, 0.5, 0.01);
        EXPECT_GT(an::snr_db(fit), 35.0);
    }

#ifndef CATENAE_TEST_EMULATED

    /// SampleRateTap's converter in its quality scenario: a frame a push and a pull, a target of 48.
    template <typename S, typename Bank>
    using converter = catenae::async<S, 1, 256, 48, 1, Bank>;

    /// A sine of `hz` at half of S's one through `j` at `rate`, for `seconds`: its SNR over the
    /// last second, with SampleRateTap's own checks of the run (no underrun, locked, the level
    /// kept within 0.01, the frequency the clocks' ratio within 2 ppm).
    template <typename J>
    double sine_snr_db(const J& j, double rate, double hz, double seconds) {
        const sig::tone_result r = sig::tone(j, rate, hz, k_ppm, 0.5, seconds);
        EXPECT_EQ(r.end.underruns, 0u) << hz;
        EXPECT_TRUE(sig::locked(r.end)) << hz;
        EXPECT_NEAR(r.amplitude, 0.5, 0.01) << hz;
        EXPECT_NEAR(r.ratio, 1.0, 2e-6) << hz;
        return r.snr_db;
    }

    /// What one tone measures in each format.
    struct row {
        double f32;
        double f64;
        double q15;
        double q31;
        double q4_27;
    };

    template <typename Bank>
    row measure(double hz) {
        const row r{sine_snr_db(converter<float, Bank>{}, 48000.0, hz, 40.0),
                    sine_snr_db(converter<double, Bank>{}, 48000.0, hz, 40.0),
                    sine_snr_db(converter<catenae::q15, Bank>{}, 48000.0, hz, 40.0),
                    sine_snr_db(converter<catenae::q31, Bank>{}, 48000.0, hz, 40.0),
                    sine_snr_db(converter<catenae::q4_27, Bank>{}, 48000.0, hz, 40.0)};
        std::printf("[ measured ] %5.0f Hz, +200 ppm, %u phases: float %.2f, double %.2f, q15 %.2f, q31 %.2f, "
                    "Q4.27 %.2f dB\n",
                    hz, static_cast<unsigned>(Bank::phases), r.f32, r.f64, r.q15, r.q31, r.q4_27);
        return r;
    }

    // SampleRateTap's floors for its float converter over the balanced bank: 114 dB at 6 kHz, 106
    // at 12 kHz and 100 at 19.5 kHz (AsrcQuality.Balanced6kHz, Balanced12kHz, Balanced19_5kHz), and
    // for q31 96 dB at 19.5 kHz (FixedPoint.AsrcQualityQ31_19_5kHz). Double, the golden model, is
    // held to float's floor; q31 and Q4.27 to float's where SampleRateTap ran no q31 (6 and 12
    // kHz) and to its 96 dB at 19.5 kHz; q15, whose floor is its format's and not the blend's, to
    // the 73 dB SampleRateTap holds it to at 997 Hz (FixedPoint.AsrcQualityQ15_997Hz). Q4.27 is
    // driven at half of its own one, 2^26, sixteen times lower in the word than q31's.
    // @relation(CAT-ASYNC-RESAMPLER-004, scope=function)
    TEST(async_tones, BalancedHoldsItsFloorsAcrossTheBand) {
        struct point {
            double hz;
            double floor_db;
            double q31_floor_db;
        };
        for (const point p : {point{6000.0, 114.0, 114.0}, point{12000.0, 106.0, 106.0}, point{19500.0, 100.0, 96.0}}) {
            const row r = measure<catenae::async_balanced>(p.hz);
            EXPECT_GT(r.f32, p.floor_db) << p.hz;
            EXPECT_GT(r.f64, p.floor_db) << p.hz;
            EXPECT_GT(r.q15, 73.0) << p.hz;
            EXPECT_GT(r.q31, p.q31_floor_db) << p.hz;
            EXPECT_GT(r.q4_27, p.q31_floor_db) << p.hz;
        }
    }

    // The transparent bank's 512 phases against balanced's 256: SampleRateTap's floor of 103 dB at
    // 19.5 kHz for its float converter (AsrcQuality.Transparent19_5kHz), the other formats held as
    // above.
    // @relation(CAT-ASYNC-RESAMPLER-004, scope=function)
    TEST(async_tones, TransparentHoldsItsFloorNearNyquist) {
        const row r = measure<catenae::async_transparent>(19500.0);
        EXPECT_GT(r.f32, 103.0);
        EXPECT_GT(r.f64, 103.0);
        EXPECT_GT(r.q15, 73.0);
        EXPECT_GT(r.q31, 103.0);
        EXPECT_GT(r.q4_27, 103.0);
    }

    /// SampleRateTap's rule for a rate other than 48 kHz (servo_config::scaled_to): the loop's
    /// bandwidths and its smoothers' corners, which are in Hz, scale with the rate, and the holds
    /// inversely, so the loop is the same a frame; the thresholds, in frames, and the deviation
    /// stay. The bank's edges are fractions of the rate and need no rule.
    catenae::async_servo_spec scaled_to(double rate) {
        const double                    r = rate / 48000.0;
        const catenae::async_servo_spec d{};
        return d.with_acquire_bandwidth_hz(d.acquire_bandwidth_hz * r)
            .with_track_bandwidth_hz(d.track_bandwidth_hz * r)
            .with_quiet_bandwidth_hz(d.quiet_bandwidth_hz * r)
            .with_acquire_smoother_hz(d.acquire_smoother_hz * r)
            .with_track_smoother_hz(d.track_smoother_hz * r)
            .with_quiet_smoother_hz(d.quiet_smoother_hz * r)
            .with_lock_hold_seconds(d.lock_hold_seconds / r)
            .with_quiet_hold_seconds(d.quiet_hold_seconds / r);
    }

    // At 16 kHz with the servo scaled to the rate, the tones at the same fractions of the rate as
    // 997 Hz, 6, 12 and 19.5 kHz at 48 kHz, over 120 s (the same frames and the same loop time
    // constants as 40 s there): SampleRateTap's floors of 132, 117, 110 and 102 dB for its float
    // converter (AsrcQuality16k.Balanced333Hz, Balanced2kHz, Balanced4kHz, Balanced6_5kHz); double
    // held to the same. With the servo left at its 48 kHz tuning the beat of the slips, 3.2 Hz
    // where it was 9.6, passes the quiet cascade 28.6 dB less attenuated: printed, not held.
    // @relation(CAT-ASYNC-SERVO-004, scope=function)
    TEST(async_tones, At16kHzAScaledServoHoldsTheSameFloors) {
        constexpr double rate = 16000.0;
        const auto made_f = converter<float, catenae::async_balanced>::from_spec(scaled_to(rate).with_rate_hz(rate));
        const auto made_d = converter<double, catenae::async_balanced>::from_spec(scaled_to(rate).with_rate_hz(rate));
        ASSERT_TRUE(made_f.has_value());
        ASSERT_TRUE(made_d.has_value());
        struct point {
            double hz;
            double floor_db;
        };
        for (const point p : {point{333.0, 132.0}, point{2000.0, 117.0}, point{4000.0, 110.0}, point{6500.0, 102.0}}) {
            const double f = sine_snr_db(*made_f, rate, p.hz, 120.0);
            const double d = sine_snr_db(*made_d, rate, p.hz, 120.0);
            std::printf("[ measured ] %5.0f Hz at 16 kHz, +200 ppm, the servo scaled: float %.2f, double %.2f dB\n",
                        p.hz, f, d);
            EXPECT_GT(f, p.floor_db) << p.hz;
            EXPECT_GT(d, p.floor_db) << p.hz;
        }
        const auto unscaled =
            converter<float, catenae::async_balanced>::from_spec(catenae::async_servo_spec{}.with_rate_hz(rate));
        ASSERT_TRUE(unscaled.has_value());
        const sig::tone_result at_48k_tuning = sig::tone(*unscaled, rate, 2000.0, k_ppm, 0.5, 120.0);
        std::printf("[ measured ]  2000 Hz at 16 kHz, +200 ppm, the servo at its 48 kHz tuning: float %.2f dB\n",
                    at_48k_tuning.snr_db);
    }

    /// The 24 pink tones of SampleRateTap's program-weighted measure, 60 Hz to 16 kHz, their
    /// amplitudes summing to 0.9 of one.
    an::tone_comb program_comb() {
        return an::tone_comb::pink(24, 60.0, 16000.0, 0.9);
    }

    /// The comb through `j` at +200 ppm for 40 s, a frame a push and a pull: the fitted tones'
    /// power over everything else in the last second.
    template <typename J>
    double program_snr_db(const J& j) {
        constexpr double    rate    = 48000.0;
        const double        in_rate = rate * (1.0 + k_ppm * 1e-6);
        const an::tone_comb comb    = program_comb();
        sig::link<J>        l(j, sig::pacing{in_rate, rate, 1, 1});
        std::vector<double> tail;
        tail.reserve(48016);
        l.run(
            40.0, [&](std::uint64_t i, std::size_t) { return comb.sample_at(i, in_rate); },
            [&](const typename sig::link<J>::value* out, std::size_t frames, std::size_t, double t) {
                if (t >= 39.0) {
                    for (std::size_t n = 0; n < frames; ++n) {
                        tail.push_back(sig::from_storage<typename sig::link<J>::format>(out[n]));
                    }
                }
            });
        EXPECT_EQ(l.report().underruns, 0u);
        EXPECT_TRUE(sig::locked(l.report()));
        return an::program_weighted_snr_db(tail, comb, rate);
    }

    // The instrument is not the floor of what follows: exact tones 0.137 ppm off the nominal
    // ratio, as a servo's settling leaves them, stored in float, measure at float's quantisation
    // (ProgramWeighted.InstrumentFloor: above 145 dB; SampleRateTap measured 151.9).
    // @relation(CAT-MEASURE-003, scope=function)
    TEST(async_tones, TheCombsInstrumentReachesFloatsFloorOffTheNominalRatio) {
        const an::tone_comb comb = program_comb();
        const double        rho  = 1.0 + 0.137e-6;
        std::vector<float>  tail(48000);
        for (std::size_t i = 0; i < tail.size(); ++i) {
            double v = 0.0;
            for (std::size_t k = 0; k < comb.freq_hz.size(); ++k) {
                v +=
                    comb.amplitude[k]
                    * std::sin(2.0 * an::pi * comb.freq_hz[k] * rho / 48000.0 * static_cast<double>(i) + comb.phase[k]);
            }
            tail[i] = static_cast<float>(v);
        }
        const double snr = an::program_weighted_snr_db(tail, comb, 48000.0);
        std::printf("[ measured ] the comb's instrument on exact tones 0.137 ppm off: %.2f dB\n", snr);
        EXPECT_GT(snr, 145.0);
    }

    // Program material, weighted as it weights itself: SampleRateTap's floors of 128 dB for the
    // balanced bank and 125 dB for the program bank, which has two thirds of balanced's taps and
    // keeps within a few dB of it here because its zeros at every multiple of the rate hold the
    // images of the loud low octaves (ProgramWeighted.BalancedBaseline, EconomyNearBalanced);
    // double held to the same. (q31 measured double's numbers to 0.01 dB, 2026-12-03.)
    // @relation(CAT-ASYNC-BANK-007, scope=function)
    TEST(async_tones, ProgramWeightedTheProgramBankStaysNearBalanced) {
        const double bal_f = program_snr_db(converter<float, catenae::async_balanced>{});
        const double bal_d = program_snr_db(converter<double, catenae::async_balanced>{});
        const double pro_f = program_snr_db(converter<float, catenae::async_program>{});
        const double pro_d = program_snr_db(converter<double, catenae::async_program>{});
        std::printf("[ measured ] program-weighted, 24 pink tones, +200 ppm: balanced float %.2f, double %.2f dB; "
                    "program float %.2f, double %.2f dB\n",
                    bal_f, bal_d, pro_f, pro_d);
        EXPECT_GT(bal_f, 128.0);
        EXPECT_GT(bal_d, 128.0);
        EXPECT_GT(pro_f, 125.0);
        EXPECT_GT(pro_d, 125.0);
    }

    // The limit the program bank trades for that, kept visible: its worst single sine, at 19.5
    // kHz, where its transition has begun (it is flat to 18 kHz) and 512 phases blend. SampleRateTap
    // measured 77.4 dB and held 70 (ProgramWeighted.EconomyWorstCaseSineIsDocumented).
    // @relation(CAT-ASYNC-BANK-007, scope=function)
    TEST(async_tones, TheProgramBankTradesItsWorstSineNearNyquist) {
        const sig::tone_result f =
            sig::tone(converter<float, catenae::async_program>{}, 48000.0, 19500.0, k_ppm, 0.5, 40.0);
        const sig::tone_result d =
            sig::tone(converter<double, catenae::async_program>{}, 48000.0, 19500.0, k_ppm, 0.5, 40.0);
        std::printf("[ measured ] 19500 Hz, +200 ppm, the program bank: float %.2f, double %.2f dB\n", f.snr_db,
                    d.snr_db);
        EXPECT_GT(f.snr_db, 70.0);
        EXPECT_GT(d.snr_db, 70.0);
        EXPECT_LT(f.snr_db, 96.0); // a limit: under the bank's own 96 dB
        EXPECT_LT(d.snr_db, 96.0);
    }

#endif // CATENAE_TEST_EMULATED

} // namespace
