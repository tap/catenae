/// @file test_tone.cpp
/// @brief tone's contract (include/catenae/tone.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "async_sine_fit.h"
#include "catenae/tone.h"
#include "generator_support.h"

namespace {

    constexpr long double k_two_pi = 6.28318530717958647692528676655900577L;

    template <typename S>
    class tone : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(tone, formats, );

    /// The error a format's samples may have, as a fraction of the amplitude (CAT-TONE-001).
    template <typename S>
    constexpr double tolerance = sizeof(S) == sizeof(float) ? 2.5e-7 : 1.0e-15;

    /// amplitude x sin(2 pi phase / 2^32), in long double.
    long double reference(std::uint32_t phase, long double amplitude) {
        return amplitude * std::sin(k_two_pi * (static_cast<long double>(phase) / 4294967296.0L));
    }

    /// The worst error of `frames` frames of `t` from reset against the formula, over the amplitude.
    template <typename S>
    double worst_error(const catenae::tone<S, 2>& t, double phase, std::size_t frames) {
        const std::vector<S> out   = generator_test::run(t, frames, {977});
        const auto           step  = static_cast<std::uint32_t>(std::llround(t.frequency() * 4294967296.0));
        std::uint32_t        at    = catenae::detail::tone_phase(phase);
        double               worst = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            const long double ref = reference(at, static_cast<long double>(t.amplitude()));
            worst = std::fmax(worst, static_cast<double>(std::fabs(static_cast<long double>(out[2 * n]) - ref)));
            EXPECT_EQ(out[2 * n], out[2 * n + 1]) << "every channel alike, frame " << n;
            at += step;
        }
        return worst / static_cast<double>(t.amplitude());
    }

    // @relation(CAT-TONE-001, scope=function)
    TYPED_TEST(tone, EveryFrameIsTheSine) {
        using sample = TypeParam;
        for (const double f : {0.01, 0.123456789, 0.25, 0.4999, 1.0 / 48.0, 997.0 / 48000.0}) {
            for (const double phase : {0.0, 0.1, 0.25, 0.7}) {
                const catenae::tone<sample, 2> t{f, sample{0.5}, phase};
                EXPECT_LE(worst_error(t, phase, 4096), tolerance<sample>) << f << " at phase " << phase;
            }
        }
        // The phase is in cycles: a quarter of one starts at the amplitude, exactly.
        const catenae::tone<sample, 1> crest{0.0, sample{0.5}, 0.25};
        EXPECT_EQ(generator_test::run(crest, 1)[0], sample{0.5});
    }

    // @relation(CAT-TONE-002, scope=function)
    TYPED_TEST(tone, ThePhaseNeverDrifts) {
        using sample = TypeParam;
        // 3 cycles in 1024 frames: the step is a multiple of 2^22, so 1024 frames repeat bit for bit.
        const catenae::tone<sample, 1> periodic{3.0 / 1024.0, sample{1}};
        const std::vector<sample>      out = generator_test::run(periodic, 4 * 1024);
        for (std::size_t n = 1024; n < out.size(); ++n) {
            ASSERT_EQ(out[n], out[n - 1024]) << n;
        }
        // After a long run the tone is where n f puts it, as closely as at its start.
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::size_t run_frames = 100000;
#else
        constexpr std::size_t run_frames = 10000000;
#endif
        const catenae::tone<sample, 1>           t{997.0 / 48000.0, sample{0.5}};
        typename catenae::tone<sample, 1>::state st{};
        t.reset(st);
        std::vector<sample> block(1000);
        for (std::size_t done = 0; done < run_frames; done += block.size()) {
            t.generate(st, catenae::span<sample>(block));
        }
        const auto    step = static_cast<std::uint32_t>(std::llround(t.frequency() * 4294967296.0));
        std::uint32_t at   = step * static_cast<std::uint32_t>(run_frames - block.size());
        for (std::size_t n = 0; n < block.size(); ++n) {
            const long double ref = reference(at, 0.5L);
            ASSERT_LE(static_cast<double>(std::fabs(static_cast<long double>(block[n]) - ref)), 0.5 * tolerance<sample>)
                << n;
            at += step;
        }
    }

    // @relation(CAT-TONE-003, scope=function)
    TYPED_TEST(tone, NoSampleExceedsTheAmplitude) {
        using sample = TypeParam;
        for (const double f : {0.25, 0.1, 1.0 / 3.0, 0.4999, 0.000123, 7.0 / 64.0}) {
            for (const double phase : {0.0, 0.25, 0.75, 0.123}) {
                const catenae::tone<sample, 1> t{f, sample{1}, phase};
                for (const sample v : generator_test::run(t, 8192)) {
                    ASSERT_LE(std::fabs(v), sample{1}) << f << " at phase " << phase;
                }
            }
        }
    }

    // @relation(CAT-TONE-004, scope=function)
    TYPED_TEST(tone, AFrequencyIsTakenModuloOne) {
        using sample = TypeParam;
        const catenae::tone<sample, 1> alias{0.75, sample{0.5}};
        const catenae::tone<sample, 1> down{-0.25, sample{0.5}};
        EXPECT_EQ(alias.frequency(), 0.75);
        EXPECT_EQ(down.frequency(), 0.75);
        EXPECT_EQ(generator_test::run(alias, 64), generator_test::run(down, 64));
        // The frequency realised is the nearest multiple of 2^-32.
        const catenae::tone<sample, 1> t{997.0 / 48000.0};
        EXPECT_NEAR(t.frequency(), 997.0 / 48000.0, 1.0 / 8589934592.0);
        EXPECT_EQ(t.frequency() * 4294967296.0, std::floor(t.frequency() * 4294967296.0));
        // Not finite: silence, at phase 0.
        for (const double bad : {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
                                 -std::numeric_limits<double>::infinity()}) {
            const catenae::tone<sample, 1> silent{bad, sample{0.5}};
            EXPECT_EQ(silent.frequency(), 0.0);
            for (const sample v : generator_test::run(silent, 16)) {
                ASSERT_EQ(v, sample{0});
            }
        }
        // Just below 1e9 in magnitude, a count with a fraction is still taken modulo 1.
        const catenae::tone<sample, 1> below{999999999.25, sample{0.5}};
        EXPECT_EQ(below.frequency(), 0.25);
        EXPECT_EQ(generator_test::run(below, 16), generator_test::run(catenae::tone<sample, 1>{0.25, sample{0.5}}, 16));
    }

    // A frequency or a phase of 1e9 or more in magnitude is 0, its fraction and all: a silent tone,
    // or one that starts at phase 0.
    // @relation(CAT-TONE-007, scope=function)
    TYPED_TEST(tone, ACountOf1e9OrMoreIsTakenAs0) {
        using sample = TypeParam;
        for (const double big : {1.0e9, 1000000000.25, -1000000000.25, 123456789012.75, -2.0e12}) {
            const catenae::tone<sample, 1> silent{big, sample{0.5}};
            EXPECT_EQ(silent.frequency(), 0.0) << big;
            for (const sample v : generator_test::run(silent, 16)) {
                ASSERT_EQ(v, sample{0}) << big;
            }
            const catenae::tone<sample, 1> started{0.125, sample{0.5}, big};
            EXPECT_EQ(started.design().phase, 0.0) << big;
            EXPECT_EQ(generator_test::run(started, 16),
                      generator_test::run(catenae::tone<sample, 1>{0.125, sample{0.5}, 0.0}, 16))
                << big;
        }
    }

    // @relation(CAT-TONE-006, scope=function)
    TYPED_TEST(tone, ADesignSetBetweenCallsKeepsThePhase) {
        using sample = TypeParam;
        using tone_t = catenae::tone<sample, 1>;
        // The design is the one realised, and a tone made from it is the tone it came from.
        const tone_t t{997.0 / 48000.0, sample{0.5}, 0.3};
        EXPECT_EQ(t.design().frequency, t.frequency());
        EXPECT_EQ(t.design().amplitude, sample{0.5});
        EXPECT_NEAR(t.design().phase, 0.3, 1.0 / 8589934592.0);
        EXPECT_EQ(generator_test::run(tone_t{t.design()}, 256), generator_test::run(t, 256));
        tone_t again = t;
        again.set_design(t.design());
        EXPECT_EQ(generator_test::run(again, 256), generator_test::run(t, 256));
        // A default design is a tone of amplitude 1 at phase 0, as the constructor's defaults are.
        EXPECT_EQ(generator_test::run(tone_t{catenae::tone_design<sample>{}.with_frequency(0.125)}, 64),
                  generator_test::run(tone_t{0.125}, 64));
        // A design set between calls moves the frequency and the amplitude from the next frame,
        // and the phase carries on: 16 frames at 1/4 are 4 whole cycles, so what follows is the
        // new tone from its start. Its phase is the next reset's.
        tone_t                 moved{0.25, sample{1}};
        typename tone_t::state st{};
        std::array<sample, 16> first{};
        std::array<sample, 64> rest{};
        moved.reset(st);
        moved.generate(st, catenae::span<sample>(first));
        moved.set_design(moved.design().with_frequency(0.125).with_amplitude(sample{0.25}).with_phase(0.5));
        EXPECT_EQ(moved.frequency(), 0.125);
        EXPECT_EQ(moved.amplitude(), sample{0.25});
        moved.generate(st, catenae::span<sample>(rest));
        const std::vector<sample> fresh = generator_test::run(tone_t{0.125, sample{0.25}}, rest.size());
        EXPECT_EQ(std::vector<sample>(rest.begin(), rest.end()), fresh);
        const std::vector<sample> restarted = generator_test::run(moved, rest.size());
        EXPECT_EQ(restarted, generator_test::run(tone_t{0.125, sample{0.25}, 0.5}, rest.size()));
    }

    // @relation(CAT-TONE-005, scope=function)
    TYPED_TEST(tone, WhatIsNotTheToneIsFarBelowIt) {
        using sample          = TypeParam;
        const double floor_db = sizeof(sample) == sizeof(float) ? 140.0 : 220.0;
        for (const double f : {0.01, 0.123456789, 0.4999, 997.0 / 48000.0}) {
            const catenae::tone<sample, 1> t{f, sample{0.5}, 0.1};
            const std::vector<sample>      out = generator_test::run(t, std::size_t{1} << 16);
            const std::vector<double>      y(out.begin(), out.end());
            const auto                     fit = catenae_test::async_fit::fit_sine(y, 0, y.size(), t.frequency());
            EXPECT_NEAR(fit.amplitude, 0.5, 1e-7);
            EXPECT_GE(catenae_test::async_fit::snr_db(fit), floor_db) << f;
        }
    }

} // namespace
