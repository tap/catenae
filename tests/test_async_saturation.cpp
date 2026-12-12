/// @file test_async_saturation.cpp
/// @brief The asynchronous converter at full scale in every fixed format: a sine at 99 % of the
/// rail, noise at the rails and a constant at each rail saturate where they pass it and never
/// wrap.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's async/tests/test_fixed_point.cpp (FullScaleSineDoesNotWrapQ15)
// and test_hardening.cpp (QuickQuality.FullScaleQ15Short) at 4496888, in q15, q31 and Q4.27; the
// noise against the double model clamped is the method of its rational engine's
// FixedPoint.FullScaleNoiseSaturatesNeverWraps, and the constant at a rail its
// FullScaleDcIsExactFromEveryPhase, asked of this converter. The fingerprints against
// SampleRateTap run at half scale, where no sum reaches a rail (the audit of 2026-12-01,
// finding 16).
//
// The rail is the storage's: a Q4.27 word saturates at +/-16, where q31's does at +/-1, in the
// one kernel they share.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/async.h"
#include "catenae/async_bank.h"
#include "catenae/sample_format.h"
#include "test_async_signal.h"

namespace {

    namespace sig = catenae_test::async_signal;

    constexpr double k_rate    = 48000.0;
    constexpr double k_in_rate = k_rate * (1.0 + 500e-6); // a slip every 2,000 output frames

    template <typename S>
    class async_saturation : public ::testing::Test {};

    using fixed_formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(async_saturation, fixed_formats, );

    /// The storage's positive rail and its negative one, in units of the format's one: just
    /// under 1 and -1, and just under 16 and -16 in Q4.27.
    template <typename S>
    double high_rail() noexcept {
        return sig::from_storage<S>(std::numeric_limits<catenae::storage_t<S>>::max());
    }

    template <typename S>
    double low_rail() noexcept {
        return sig::from_storage<S>(std::numeric_limits<catenae::storage_t<S>>::min());
    }

    /// One step of the storage, in units of the format's one.
    template <typename S>
    double lsb() noexcept {
        return 1.0 / sig::unity<S>();
    }

    // A 1 kHz sine at 99 % of the rail through +500 ppm: a sum that wrapped would step by about
    // twice the rail, and a clean sine's second difference is at most A w^2. SampleRateTap's
    // bound: 1.5 times that and 4 LSBs. On the hosted legs its 8 s a frame at a time, the last 4
    // judged; under an emulator its own short run, 1 s in 8-frame buffers, the last half judged.
    // @relation(CAT-ASYNC-RESAMPLER-006, scope=function)
    TYPED_TEST(async_saturation, ASineAtTheRailNeverWraps) {
        using format = TypeParam;
#ifdef CATENAE_TEST_EMULATED
        constexpr std::size_t block   = 8;
        constexpr double      seconds = 1.0;
#else
        constexpr std::size_t block   = 1;
        constexpr double      seconds = 8.0;
#endif
        using link = catenae::async<format, 1, 256, 48, block, catenae::async_balanced>;
        const link          j{};
        sig::link<link>     l(j, sig::pacing{k_in_rate, k_rate, block, block});
        const double        rail = high_rail<format>();
        const double        w    = 2.0 * sig::pi * 1000.0 / k_rate;
        std::vector<double> tail;
        tail.reserve(static_cast<std::size_t>(seconds * k_rate / 2.0) + 16);
        l.run(
            seconds,
            [rail, w](std::uint64_t i, std::size_t) { return 0.99 * rail * std::sin(w * static_cast<double>(i)); },
            [&](const catenae::storage_t<format>* out, std::size_t frames, std::size_t, double t) {
                if (t > seconds / 2.0) {
                    for (std::size_t n = 0; n < frames; ++n) {
                        tail.push_back(sig::from_storage<format>(out[n]));
                    }
                }
            });
        ASSERT_GT(tail.size(), static_cast<std::size_t>(seconds * k_rate / 2.0) - 16);
        EXPECT_EQ(l.report().underruns, 0u);
        const double bound = 1.5 * 0.99 * rail * w * w + 4.0 * lsb<format>();
        double       worst = 0.0;
        double       peak  = 0.0;
        for (std::size_t n = 1; n + 1 < tail.size(); ++n) {
            worst = std::max(worst, std::fabs(tail[n + 1] - 2.0 * tail[n] + tail[n - 1]));
            peak  = std::max(peak, std::fabs(tail[n]));
        }
        std::printf("[ measured ] a sine at 0.99 of the rail: its peak %.5f of the rail, its largest second difference "
                    "%.4f of a clean sine's\n",
                    peak / rail, worst / (0.99 * rail * w * w));
        EXPECT_LT(worst, bound);
        EXPECT_GT(peak, 0.98 * rail);
    }

    /// What full-scale noise measured against the double model.
    struct clipped {
        double      worst;   ///< the farthest an output is from the model's, clamped to the rails
        std::size_t at_rail; ///< outputs the model put past a rail
        std::size_t frames;  ///< outputs compared
    };

    /// Frame `i` of noise at the rails: one rail or the other, by a hash of the index, so two
    /// converters given it take the same frames.
    template <typename S>
    double rail_noise(std::uint64_t i) noexcept {
        std::uint64_t z = (i + 1u) * 0x9E3779B97F4A7C15u;
        z ^= z >> 31u;
        z *= 0xBF58476D1CE4E5B9u;
        z ^= z >> 29u;
        return (z & 1u) != 0u ? high_rail<S>() : low_rail<S>();
    }

    /// Every output of `frames` pulls of one frame, after the fade-in, of the converter in `F`
    /// over `Bank` fed the rails' noise of `S`, two clocks 500 ppm apart, a frame a push and a
    /// pull, in units of the format's one.
    template <typename S, typename F, typename Bank>
    std::vector<double> noise_through(std::size_t frames) {
        using link = catenae::async<F, 1, 256, 48, 1, Bank>;
        const link          j{};
        sig::link<link>     l(j, sig::pacing{k_in_rate, k_rate, 1, 1});
        std::vector<double> out;
        out.reserve(frames);
        l.run(
            static_cast<double>(frames) / k_rate, [](std::uint64_t i, std::size_t) { return rail_noise<S>(i); },
            [&](const catenae::storage_t<F>* y, std::size_t, std::size_t made, double) {
                if (made == 1 && l.state().fade_left == 0u) {
                    out.push_back(sig::from_storage<F>(y[0]));
                }
            });
        EXPECT_EQ(l.report().underruns, 0u);
        return out;
    }

    /// Noise at the rails through the converter in `S` and through the one in double on the same
    /// values and the same clocks. The servo reads counts and the read position alone, so the
    /// two move alike, frame for frame.
    template <typename S, typename Bank>
    clipped noise_against_the_model(std::size_t frames) {
        const std::vector<double> fixed = noise_through<S, S, Bank>(frames);
        const std::vector<double> model = noise_through<S, double, Bank>(frames);
        const double              hi    = high_rail<S>();
        const double              lo    = low_rail<S>();
        clipped                   c{0.0, 0, fixed.size()};
        EXPECT_EQ(fixed.size(), model.size());
        for (std::size_t n = 0; n < fixed.size() && n < model.size(); ++n) {
            c.worst = std::max(c.worst, std::fabs(fixed[n] - std::min(std::max(model[n], lo), hi)));
            c.at_rail += (model[n] > hi || model[n] < lo) ? 1u : 0u;
        }
        return c;
    }

    // Noise at the rails is the densest drive there is: a row's sum of magnitudes is well over 1,
    // so the double model's output passes a rail in two frames of five, and there the fixed
    // format must give the rail. Every output is the model's, clamped, within the format's own
    // error at full scale; a wrap would be about two rails away. The bounds are twice what
    // x86-64 measured (GCC 13, contraction off, `ctest -R NoiseAtTheRails -V`), in units of the
    // format's one: q15 over fast and balanced 7.2e-4 and 8.7e-4 (Q1.14 coefficients, a Q15
    // blend), q31 3.3e-8 and 2.3e-8, Q4.27 sixteen times q31's.
    // @relation(CAT-ASYNC-RESAMPLER-006, scope=function)
    TYPED_TEST(async_saturation, NoiseAtTheRailsIsTheDoubleModelClamped) {
        using format = TypeParam;
#ifdef CATENAE_TEST_EMULATED
        constexpr std::size_t frames = 4800; // the double model in software: a tenth of a second
#else
        constexpr std::size_t frames = 48000;
#endif
        const clipped fast     = noise_against_the_model<format, catenae::async_fast>(frames);
        const clipped balanced = noise_against_the_model<format, catenae::async_balanced>(frames);
        std::printf("[ measured ] noise at the rails: fast within %.3g of the clamped model, %u of %u frames at a "
                    "rail; balanced within %.3g, %u of %u\n",
                    fast.worst, static_cast<unsigned>(fast.at_rail), static_cast<unsigned>(fast.frames), balanced.worst,
                    static_cast<unsigned>(balanced.at_rail), static_cast<unsigned>(balanced.frames));
        const double one       = high_rail<format>() > 2.0 ? 16.0 : 1.0; // the rail, in the format's ones
        const bool   is_q15    = sizeof(catenae::storage_t<format>) == 2;
        const double fast_most = is_q15 ? 2.0 * 7.2e-4 : 2.0 * 3.3e-8 * one;
        const double bal_most  = is_q15 ? 2.0 * 8.7e-4 : 2.0 * 2.3e-8 * one;
        EXPECT_LT(fast.worst, fast_most);
        EXPECT_LT(balanced.worst, bal_most);
        EXPECT_GT(fast.at_rail, frames / 4);
        EXPECT_GT(balanced.at_rail, frames / 4);
    }

    /// A constant at `level` (a rail) through +500 ppm, 0.2 s a frame at a time: the farthest an
    /// output is from it once the fade-in is over, in units of the format's one, and whether any
    /// output took the other sign.
    template <typename S>
    double constant_at(catenae::storage_t<S> level, bool& other_sign) {
        using value = catenae::storage_t<S>;
        using link  = catenae::async<S, 1, 256, 48, 1, catenae::async_balanced>;
        const link      j{};
        sig::link<link> l(j, sig::pacing{k_in_rate, k_rate, 1, 1});
        const double    x     = sig::from_storage<S>(level);
        double          worst = 0.0;
        std::size_t     seen  = 0;
        l.run(
            0.2, [x](std::uint64_t, std::size_t) { return x; },
            [&](const value* out, std::size_t, std::size_t made, double) {
                if (made == 1 && l.state().fade_left == 0u) {
                    worst      = std::max(worst, std::fabs(sig::from_storage<S>(out[0]) - x));
                    other_sign = other_sign || (out[0] < 0) != (level < 0);
                    ++seen;
                }
            });
        EXPECT_GT(seen, 9000u);
        return worst;
    }

    // A constant at each rail stays there through every phase: no output takes the other sign,
    // and each is within the card's ripple of the rail (catenae/detail/async_resampler.h: a
    // constant at half scale through the balanced bank ripples 5.5e-4 of full scale in q15 and
    // 1.4e-8 in q31, the blend's truncation; at the rail the same blend loses twice that). Pinned
    // at twice what x86-64 measured (GCC 13, `ctest -R AConstantAtARail -V`): q15 1.16e-3, q31
    // and Q4.27 2.9e-8, in units of the rail.
    // @relation(CAT-ASYNC-RESAMPLER-006, scope=function)
    TYPED_TEST(async_saturation, AConstantAtARailStaysAtIt) {
        using format            = TypeParam;
        using value             = catenae::storage_t<format>;
        bool         other_sign = false;
        const double high       = constant_at<format>(std::numeric_limits<value>::max(), other_sign);
        const double low        = constant_at<format>(std::numeric_limits<value>::min(), other_sign);
        const double rail       = high_rail<format>();
        std::printf("[ measured ] a constant at the rails: within %.3g and %.3g of the rail\n", high / rail,
                    low / rail);
        EXPECT_FALSE(other_sign);
        const double most = sizeof(value) == 2 ? 2.0 * 1.16e-3 : 2.0 * 2.9e-8;
        EXPECT_LT(high / rail, most);
        EXPECT_LT(low / rail, most);
    }

} // namespace
