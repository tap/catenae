/// @file test_analysis.cpp
/// @brief The battery of the battery's own measurement instruments (catenae_test/analysis.h):
/// an instrument that cannot measure a clean signal cleanly would weaken every quality bound
/// stated with it.
//
// Copyright 2026 Timothy Place
//
// Carried from DspTap's tests/test_analysis.cpp and test_analysis_typed.cpp (NOTICE.md). The
// instruments reach their floors on exact synthetic signals, and read an integer sample as its
// Q0.15 or Q0.31 fraction. That the port computes DspTap's bits was checked once, out of tree,
// against DspTap's own headers at 4b30a02 on the same samples in float, double, Q15 and Q31:
// every field of every fit equal, 2026-12-03.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>

#include "catenae_test/analysis.h"

namespace {

    namespace an = catenae_test::analysis;

#if defined(CATENAE_TEST_EMULATED)
    constexpr bool k_short = true; // under an emulator a fit's sines are the budget
#else
    constexpr bool k_short = false;
#endif

    bool same_bits(double a, double b) {
        return std::memcmp(&a, &b, sizeof a) == 0;
    }

    ::testing::AssertionResult fits_are_bit_identical(const an::sine_fit& a, const an::sine_fit& b) {
        const bool same = same_bits(a.amplitude, b.amplitude) && same_bits(a.phase, b.phase) && same_bits(a.dc, b.dc)
                          && same_bits(a.residual_rms, b.residual_rms) && same_bits(a.freq_norm, b.freq_norm);
        if (same) {
            return ::testing::AssertionSuccess();
        }
        return ::testing::AssertionFailure() << "amplitude " << a.amplitude << " vs " << b.amplitude << ", residual "
                                             << a.residual_rms << " vs " << b.residual_rms;
    }

    /// The fraction bits an instrument reads I at.
    template <typename I>
    constexpr int fraction_bits() {
        return 8 * static_cast<int>(sizeof(I)) - 1;
    }

    /// A signal in double rounded to I, half away from zero, saturating.
    template <typename I>
    std::vector<I> quantise(const std::vector<double>& x) {
        const double   scale = std::ldexp(1.0, fraction_bits<I>());
        std::vector<I> q(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            const double v = std::round(x[i] * scale);
            q[i]           = static_cast<I>(std::fmin(std::fmax(v, -scale), scale - 1.0));
        }
        return q;
    }

    /// What quantise() kept, as fractions in double.
    template <typename I>
    std::vector<double> fractions(const std::vector<I>& q) {
        const double        scale = std::ldexp(1.0, fraction_bits<I>());
        std::vector<double> d(q.size());
        for (std::size_t i = 0; i < q.size(); ++i) {
            d[i] = static_cast<double>(q[i]) / scale;
        }
        return d;
    }

    // An exact tone in float is fitted to its storage's quantisation: above 100 dB.
    // @relation(CAT-MEASURE-001, scope=function)
    TEST(analysis, FitRecoversAnExactTone) {
        const double       nu = 997.0 / 48000.0;
        std::vector<float> x(k_short ? 4096 : 16384);
        for (std::size_t i = 0; i < x.size(); ++i) {
            x[i] = static_cast<float>(0.5 * std::sin(2.0 * an::pi * nu * static_cast<double>(i) + 0.3));
        }
        const an::sine_fit fit = an::fit_sine(x, nu);
        EXPECT_NEAR(fit.amplitude, 0.5, 1e-6);
        EXPECT_NEAR(fit.dc, 0.0, 1e-6);
        EXPECT_GT(an::snr_db(fit), 100.0);
    }

    // A tone 5 ppm off the guess, as a converter's settling estimate leaves it: the tracked fit
    // finds the frequency and the floor, where a fit at the guess would book the offset as residual.
    // @relation(CAT-MEASURE-001, scope=function)
    TEST(analysis, TrackedFitAbsorbsASmallFrequencyOffset) {
        const double       nu_true = (997.0 / 48000.0) * (1.0 + 5e-6);
        std::vector<float> x(k_short ? 16384 : 65536);
        for (std::size_t i = 0; i < x.size(); ++i) {
            x[i] = static_cast<float>(0.5 * std::sin(2.0 * an::pi * nu_true * static_cast<double>(i)));
        }
        const an::sine_fit fit = an::fit_sine_tracked(x, 997.0 / 48000.0);
        // The requirement's 1e-10 is the hosted window's: a quarter of the frames, as an emulated
        // leg takes, resolve the frequency eight times less finely (the error goes as n^-3/2).
        EXPECT_NEAR(fit.freq_norm, nu_true, k_short ? 1e-9 : 1e-10);
        EXPECT_NEAR(fit.amplitude, 0.5, 1e-6);
        EXPECT_GT(an::snr_db(fit), 100.0);
        EXPECT_LT(an::snr_db(an::fit_sine(x, 997.0 / 48000.0)), 80.0); // the fixed fit, for contrast
    }

    // The comb's amplitudes sum to its peak, so its value never passes it.
    // @relation(CAT-MEASURE-003, scope=function)
    TEST(analysis, CombIsBoundedByItsPeakSum) {
        const an::tone_comb comb = an::tone_comb::pink(24, 40.0, 20000.0, 0.5);
        ASSERT_EQ(comb.freq_hz.size(), 24u);
        double sum = 0.0;
        for (const double a : comb.amplitude) {
            sum += a;
        }
        EXPECT_NEAR(sum, 0.5, 1e-12);
        const std::uint64_t frames = k_short ? 4800 : 48000;
        for (std::uint64_t i = 0; i < frames; ++i) {
            ASSERT_LE(std::fabs(comb.sample_at(i, 48000.0)), 0.5 + 1e-9);
        }
    }

    // The joint fit reaches float's quantisation on exact tones, where fitting and subtracting a
    // tone at a time floors near 48 dB.
    // @relation(CAT-MEASURE-003, scope=function)
    TEST(analysis, JointFitReachesTheQuantisationFloorOnExactTones) {
        const an::tone_comb comb = an::tone_comb::pink(12, 40.0, 20000.0, 0.5);
        std::vector<float>  tail(k_short ? 8192 : 32768);
        for (std::size_t i = 0; i < tail.size(); ++i) {
            tail[i] = static_cast<float>(comb.sample_at(i, 48000.0));
        }
        EXPECT_GT(an::program_weighted_snr_db(tail, comb, 48000.0), 90.0);
    }

    /// An integer range is read as fractions, exactly: its fit is the double instrument's on the
    /// same fractions bit for bit, and the unquantised signal's within the quantisation noise,
    /// whose residual is 1 / sqrt(12) of an LSB. The exponent reports the fit of x * 2^e. The SNR
    /// is held from both sides: every floor stated with these instruments is a lower bound, which
    /// an instrument that read high would loosen and no one-sided check here would catch.
    template <typename I>
    void quantised_sine_agrees(double residual_lsb_expected, double snr_db, double amplitude_max_lsb,
                               double dc_max_lsb) {
        const double        lsb = std::ldexp(1.0, -fraction_bits<I>());
        const double        nu  = 997.0 / 48000.0;
        std::vector<double> exact(16384);
        for (std::size_t i = 0; i < exact.size(); ++i) {
            exact[i] = 0.5 * std::sin(2.0 * an::pi * nu * static_cast<double>(i) + 0.3);
        }
        const std::vector<I> q = quantise<I>(exact);

        const an::sine_fit fit_q = an::fit_sine(q, nu);
        const an::sine_fit fit_f = an::fit_sine(fractions(q), nu);
        const an::sine_fit fit_x = an::fit_sine(exact, nu);
        EXPECT_TRUE(fits_are_bit_identical(fit_q, fit_f)) << "the integer read is not the exact fraction";
        if (!k_short) {
            EXPECT_TRUE(fits_are_bit_identical(an::fit_sine_tracked(q, nu * (1.0 + 5e-6)),
                                               an::fit_sine_tracked(fractions(q), nu * (1.0 + 5e-6))));
        }

        const double residual_lsb = fit_q.residual_rms / lsb;
        const double amp_dev_lsb  = std::fabs(fit_q.amplitude - fit_x.amplitude) / lsb;
        const double dc_dev_lsb   = std::fabs(fit_q.dc - fit_x.dc) / lsb;
        std::printf("%s quantised sine: residual %.4f LSB rms (1/sqrt(12) = %.4f), snr %.2f dB, |amplitude - exact| "
                    "%.3e LSB, |dc - exact| %.3e LSB\n",
                    sizeof(I) == 2 ? "Q15" : "Q31", residual_lsb, 1.0 / std::sqrt(12.0), an::snr_db(fit_q), amp_dev_lsb,
                    dc_dev_lsb);
        EXPECT_GT(residual_lsb, residual_lsb_expected / 2.0);
        EXPECT_LT(residual_lsb, residual_lsb_expected * 2.0);
        EXPECT_NEAR(an::snr_db(fit_q), snr_db, 0.5);
        EXPECT_LT(amp_dev_lsb, amplitude_max_lsb);
        EXPECT_LT(dc_dev_lsb, dc_max_lsb);

        for (const int e : {-3, 2}) {
            const double       k     = std::ldexp(1.0, e);
            const an::sine_fit fit_e = an::fit_sine(q, nu, e);
            EXPECT_TRUE(same_bits(fit_e.amplitude, fit_q.amplitude * k)) << e;
            EXPECT_TRUE(same_bits(fit_e.residual_rms, fit_q.residual_rms * k)) << e;
            EXPECT_TRUE(same_bits(fit_e.dc, fit_q.dc * k)) << e;
            EXPECT_TRUE(same_bits(fit_e.phase, fit_q.phase)) << e;
            EXPECT_TRUE(same_bits(fit_e.freq_norm, fit_q.freq_norm)) << e;
            if (!k_short) {
                const double       nu_off  = nu * (1.0 + 5e-6);
                const an::sine_fit track_0 = an::fit_sine_tracked(q, nu_off);
                const an::sine_fit track_e = an::fit_sine_tracked(q, nu_off, e); // the exponent is forwarded
                EXPECT_TRUE(same_bits(track_e.amplitude, track_0.amplitude * k)) << e;
                EXPECT_TRUE(same_bits(track_e.freq_norm, track_0.freq_norm)) << e;
            }
        }
    }

    // DspTap's measurements (x86-64, glibc 2.39, GCC 13.3): Q15 residual 0.2886 LSB rms, 92.07 dB
    // (theory 1.76 + 6.02 x 15 - 6.02), |amplitude - exact| 1.69e-3 LSB, |dc| 2.60e-3 LSB; pinned
    // at twice the deviations and within 0.5 dB of the SNR. The test prints what it measures.
    // @relation(CAT-MEASURE-002, scope=function)
    TEST(analysis, AQ15RangeIsReadAsItsFractions) {
        quantised_sine_agrees<std::int16_t>(0.2886, 92.07, 1.69e-3 * 2.0, 2.60e-3 * 2.0);
    }

    // Q31: residual 0.2873 LSB rms, 188.44 dB, |amplitude - exact| 2.04e-4 LSB, |dc| 2.58e-3 LSB.
    // @relation(CAT-MEASURE-002, scope=function)
    TEST(analysis, AQ31RangeIsReadAsItsFractions) {
        quantised_sine_agrees<std::int32_t>(0.2873, 188.44, 2.04e-4 * 2.0, 2.58e-3 * 2.0);
    }

#ifndef CATENAE_TEST_EMULATED // three joint fits of 32,768 frames: the hosted legs' test
    // The joint fit over integer ranges is the double instrument on the same fractions, and a
    // quantised comb scores at its format's floor: DspTap measured 83.86 dB in Q15 and 180.15 dB in
    // Q31 (12 pink tones, 32,768 frames at 48 kHz, peak sum 0.5), pinned within 1 dB, above as
    // below.
    // @relation(CAT-MEASURE-003, scope=function)
    TEST(analysis, AQuantisedCombScoresAtItsFormatsFloor) {
        const an::tone_comb comb = an::tone_comb::pink(12, 40.0, 20000.0, 0.5);
        std::vector<double> exact(32768);
        for (std::size_t i = 0; i < exact.size(); ++i) {
            exact[i] = comb.sample_at(i, 48000.0);
        }
        const auto   q15     = quantise<std::int16_t>(exact);
        const auto   q31     = quantise<std::int32_t>(exact);
        const double snr_q15 = an::program_weighted_snr_db(q15, comb, 48000.0);
        const double snr_q31 = an::program_weighted_snr_db(q31, comb, 48000.0);
        EXPECT_TRUE(same_bits(snr_q15, an::program_weighted_snr_db(fractions(q15), comb, 48000.0)));
        EXPECT_TRUE(same_bits(snr_q31, an::program_weighted_snr_db(fractions(q31), comb, 48000.0)));
        std::printf("program-weighted snr on the quantised comb: Q15 %.2f dB, Q31 %.2f dB\n", snr_q15, snr_q31);
        EXPECT_NEAR(snr_q15, 83.86, 1.0);
        EXPECT_NEAR(snr_q31, 180.15, 1.0);
    }
#endif

} // namespace
