/// @file test_async_non_finite.cpp
/// @brief A burst of NaN and infinities through the asynchronous converter: it leaves with the
/// window, stays in its channel, and never reaches the servo.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's async/tests/test_non_finite.cpp
// (NonFinite.BurstClearsAfterOneWindowAndLeavesTheServoAlone) at 4496888, in float and double.
// PLAN.md 3.4 has content as no precondition: a non-finite float poisons a recursive state until
// it is reset. This converter has no recursion a frame can reach: the servo reads counts and the
// read position, never a frame, and the resampler is a FIR over the newest taps, its sums cleared
// each output frame. So the converter that took the burst and a twin given the tone in its place,
// on the same two clocks, give the same report bit for bit at every pull and the same output
// outside the burst's window, and the other channel never sees it. The fixed formats have no
// non-finite value (the audit of 2026-12-01, finding 16).

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/async.h"
#include "catenae/async_bank.h"
#include "catenae/span.h"
#include "test_async_signal.h"

namespace {

    namespace sig = catenae_test::async_signal;

    constexpr std::size_t k_none = ~std::size_t{0};

    template <typename S>
    class async_non_finite : public ::testing::Test {};

    using floating_formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(async_non_finite, floating_formats, );

    /// The burst: NaN, +infinity and -infinity in turn.
    template <typename S>
    S burst_value(std::uint64_t i) noexcept {
        switch (i % 3u) {
        case 0:
            return std::numeric_limits<S>::quiet_NaN();
        case 1:
            return std::numeric_limits<S>::infinity();
        default:
            return -std::numeric_limits<S>::infinity();
        }
    }

    template <typename T>
    bool same_bits(const T& a, const T& b) noexcept {
        return std::memcmp(&a, &b, sizeof(T)) == 0;
    }

    bool same_report(const catenae::async_report& a, const catenae::async_report& b) noexcept {
        return a.phase == b.phase && same_bits(a.ppm, b.ppm) && same_bits(a.fill_frames, b.fill_frames)
               && a.underruns == b.underruns && a.overruns == b.overruns && a.resyncs == b.resyncs;
    }

    /// The comparison, made buffer by buffer as the outputs arrive (an embedded leg's heap holds no
    /// whole stream): channel 0 carries the burst, every other channel is its twin's throughout.
    template <typename S>
    struct burst_tally {
        std::size_t outputs      = 0;
        std::size_t hits         = 0;      ///< channel-0 outputs that differ from the twin's
        std::size_t first        = k_none; ///< the first of them
        std::size_t last         = 0;      ///< the last of them
        std::size_t other_moved  = k_none; ///< the first output where another channel differs
        std::size_t finite_moved = k_none; ///< the first differing output that is finite
        std::size_t nonfinite_ok = k_none; ///< the first matching output that is non-finite

        void observe(const S* hit, const S* twin, std::size_t frames, std::size_t channels) {
            for (std::size_t n = 0; n < frames; ++n, ++outputs) {
                for (std::size_t c = 1; c < channels; ++c) {
                    if (!same_bits(hit[n * channels + c], twin[n * channels + c]) && other_moved == k_none) {
                        other_moved = outputs;
                    }
                }
                const S y = hit[n * channels];
                if (!same_bits(y, twin[n * channels])) {
                    if (std::isfinite(y) && finite_moved == k_none) {
                        finite_moved = outputs;
                    }
                    first = first == k_none ? outputs : first;
                    last  = outputs;
                    ++hits;
                }
                else if (!std::isfinite(y) && nonfinite_ok == k_none) {
                    nonfinite_ok = outputs;
                }
            }
        }
    };

    // Two clocks 200 ppm apart in 32-frame pushes and 24-frame pulls, a pattern the card has
    // locking within 5 s (CAT-ASYNC-001), a 997 Hz sine beside a 441 Hz one. On the hosted legs
    // the burst, 24 frames on channel 0, arrives at 6 s, locked, and the run goes on to 8 s; under
    // an emulator it arrives at 0.1 s of 0.3, the converter still acquiring, and the lock is not
    // asked for. SampleRateTap's bounds: the outputs that differ are all non-finite and span at
    // most the burst, the bank's taps and one slip; the report is the twin's at every pull; a
    // second of clean output follows (a tenth under an emulator); the estimate's mean over the
    // last two seconds is within 50 ppm.
    // @relation(CAT-ASYNC-001, CAT-ASYNC-RESAMPLER-007, scope=function)
    TYPED_TEST(async_non_finite, ABurstLeavesWithTheWindowAndTheServoNeverSeesIt) {
        using format                       = TypeParam;
        constexpr std::size_t channels     = 2;
        constexpr std::size_t push_frames  = 32;
        constexpr std::size_t pull_frames  = 24;
        constexpr std::size_t burst_frames = 24;
        constexpr double      rate         = 48000.0;
        constexpr double      in_rate      = rate * (1.0 + 200e-6);
#ifdef CATENAE_TEST_EMULATED
        constexpr double        seconds     = 0.3;
        constexpr std::uint64_t burst_at    = 4800;
        constexpr std::size_t   clean_after = 4800;
#else
        constexpr double        seconds     = 8.0;
        constexpr std::uint64_t burst_at    = 288000;
        constexpr std::size_t   clean_after = 48000;
#endif
        using link = catenae::async<format, channels, 1024, 64, push_frames, catenae::async_balanced>;
        const link j{};
        auto       hit  = std::make_unique<typename link::state>();
        auto       twin = std::make_unique<typename link::state>();

        std::vector<format> in_hit(push_frames * channels);
        std::vector<format> in_twin(push_frames * channels);
        std::vector<format> out_hit(pull_frames * channels);
        std::vector<format> out_twin(pull_frames * channels);
        burst_tally<format> tally;

        double        t_in            = 0.0;
        double        t_out           = 0.0;
        std::uint64_t idx             = 0;
        bool          locked_at_burst = false;
        std::size_t   reports         = 0;
        std::size_t   moved           = 0;
        double        ppm_sum         = 0.0;
        std::size_t   ppm_n           = 0;
        while (t_out < seconds) {
            if (t_in <= t_out) {
                if (idx <= burst_at && idx + push_frames > burst_at) {
                    locked_at_burst = sig::locked(j.report(*hit));
                }
                for (std::size_t f = 0; f < push_frames; ++f, ++idx) {
                    const double t            = static_cast<double>(idx);
                    const format left         = static_cast<format>(0.5 * std::sin(2.0 * sig::pi * 997.0 * t / rate));
                    const format right        = static_cast<format>(0.5 * std::sin(2.0 * sig::pi * 441.0 * t / rate));
                    const bool   burst        = idx >= burst_at && idx < burst_at + burst_frames;
                    in_hit[f * channels]      = burst ? burst_value<format>(idx) : left;
                    in_twin[f * channels]     = left;
                    in_hit[f * channels + 1]  = right;
                    in_twin[f * channels + 1] = right;
                }
                const std::size_t took = j.push(*hit, catenae::span<const format>(in_hit.data(), in_hit.size()));
                ASSERT_EQ(j.push(*twin, catenae::span<const format>(in_twin.data(), in_twin.size())), took);
                t_in += static_cast<double>(push_frames) / in_rate;
                continue;
            }
            const std::size_t made = j.pull(*hit, catenae::span<format>(out_hit.data(), out_hit.size()));
            ASSERT_EQ(j.pull(*twin, catenae::span<format>(out_twin.data(), out_twin.size())), made);
            const catenae::async_report r = j.report(*hit);
            moved += same_report(r, j.report(*twin)) ? 0u : 1u;
            ++reports;
            if (t_out >= seconds - 2.0) {
                ppm_sum += static_cast<double>(r.ppm);
                ++ppm_n;
            }
            tally.observe(out_hit.data(), out_twin.data(), pull_frames, channels);
            t_out += static_cast<double>(pull_frames) / rate;
        }

        const catenae::async_report end = j.report(*hit);
        std::printf("[ measured ] a burst of %u frames: %u outputs differ, over a span of %u; the estimate's mean "
                    "%+.2f ppm; %u reports compared\n",
                    static_cast<unsigned>(burst_frames), static_cast<unsigned>(tally.hits),
                    static_cast<unsigned>(tally.hits == 0 ? 0u : tally.last - tally.first + 1),
                    ppm_sum / static_cast<double>(ppm_n), static_cast<unsigned>(reports));
        EXPECT_EQ(moved, 0u) << "the servo saw the burst";
        EXPECT_EQ(tally.other_moved, k_none) << "the burst reached the other channel";
        EXPECT_EQ(tally.finite_moved, k_none) << "a finite output moved";
        EXPECT_EQ(tally.nonfinite_ok, k_none) << "a non-finite output outside the burst's reach";
        ASSERT_GE(tally.hits, burst_frames);
        EXPECT_LE(tally.last - tally.first + 1, burst_frames + catenae::async_balanced::taps + 1);
        EXPECT_GT(tally.outputs - tally.last, clean_after);
        EXPECT_EQ(end.underruns, 0u);
        EXPECT_EQ(end.resyncs, 0u);
#ifndef CATENAE_TEST_EMULATED
        EXPECT_TRUE(locked_at_burst);
        EXPECT_TRUE(sig::locked(end));
        EXPECT_NEAR(ppm_sum / static_cast<double>(ppm_n), 200.0, 50.0);
        EXPECT_GT(reports, 8000u);
#else
        static_cast<void>(locked_at_burst);
#endif
    }

} // namespace
