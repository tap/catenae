/// @file test_async_tracking.cpp
/// @brief The asynchronous converter following a clock: its servo against the plant it is
/// designed for, a drift ramp through the converter, and the slips a steady offset makes.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's async/tests/test_servo.cpp (LocksFromConstantOffsetAndNullsError,
// TracksSlowDriftRampWithBoundedLag, BandwidthSwitchIsTransientFree, DropoutResetKeepsPpmEstimate)
// and test_lock.cpp (TracksDriftRampWithoutUnlocking, WholeSampleSlipsAreGlitchFree) at 4496888,
// with their bounds. catenae's servo is float, judges its promotions on the quiet cascade and
// hands a stage the plain mean of its hold (catenae/async_servo.h), so these are not that code's
// tests run again: they are its promises asked of this one.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/async.h"
#include "catenae/async_bank.h"
#include "catenae/async_servo.h"
#include "test_async_signal.h"

namespace {

    namespace sig = catenae_test::async_signal;
    using catenae::async_stage;

    constexpr double      k_rate   = 48000.0;
    constexpr float       k_target = 48.0f;
    constexpr std::size_t k_block  = 32;
    constexpr double      k_dt     = static_cast<double>(k_block) / k_rate;

    /// The plant the servo is designed for, alone: a backlog that integrates the deviation the
    /// servo has not yet applied, read once every pull of 32 frames. No ring, no resampler.
    class plant {
      public:
        plant()
        : m_servo(*catenae::async_servo::from_spec(catenae::async_servo_spec{}.with_rate_hz(k_rate), 1)) {
            catenae::detail::async_servo_restart(m_servo, m_state, false, k_target);
        }

        /// One pull at a true deviation of `eps`: the servo reads the backlog, and the backlog
        /// moves by what the estimate leaves.
        void step(double eps) {
            const float estimate = catenae::detail::async_servo_update(
                m_servo, m_state, k_target, static_cast<float>(m_backlog), static_cast<std::uint32_t>(k_block));
            m_backlog += (eps - static_cast<double>(estimate)) * k_rate * k_dt;
        }

        /// Tracking or quiet.
        bool locked() const {
            return m_state.stage != async_stage::acquire;
        }

        /// The estimate, as a deviation.
        double estimate() const {
            return static_cast<double>(m_state.estimate);
        }

        /// How far the backlog is from the target, in frames.
        double error() const {
            return std::fabs(m_backlog - static_cast<double>(k_target));
        }

        /// A dropout, the estimate kept, or a restart, the estimate forgotten.
        void restart(bool keep_estimate) {
            catenae::detail::async_servo_restart(m_servo, m_state, keep_estimate, k_target);
        }

      private:
        catenae::async_servo       m_servo;
        catenae::async_servo_state m_state{};
        double                     m_backlog = static_cast<double>(k_target);
    };

    // A constant +300 ppm: locked within 1.5 s, and after 30 s still locked with no standing error
    // in the backlog (a type-2 loop: within 0.05 of a frame) and the estimate within 1 ppm
    // (Servo.LocksFromConstantOffsetAndNullsError).
    // @relation(CAT-ASYNC-SERVO-005, scope=function)
    TEST(async_tracking, TheServoNullsAConstantOffset) {
        plant        p;
        const double eps       = 300e-6;
        double       locked_at = -1.0;
        for (double t = 0.0; t < 30.0; t += k_dt) {
            p.step(eps);
            if (locked_at < 0.0 && p.locked()) {
                locked_at = t;
            }
        }
        std::printf("[ measured ] +300 ppm on the plant: locked at %.3f s; after 30 s the backlog %.4f frames from the "
                    "target, the estimate %+.3f ppm\n",
                    locked_at, p.error(), p.estimate() * 1e6);
        EXPECT_GE(locked_at, 0.0);
        EXPECT_LT(locked_at, 1.5);
        EXPECT_TRUE(p.locked());
        EXPECT_LT(p.error(), 0.05);
        EXPECT_NEAR(p.estimate(), eps, 1e-6);
    }

    // A clock drifting 1 ppm a second, as temperature moves an oscillator, after 5 s at rest: over
    // the last 15 s of 20 the backlog stays within a frame of the target (the loop's acceleration
    // error at the quiet stage's 0.05 Hz is 0.49 of a frame), it stays locked, and the estimate
    // ends within 2 ppm (Servo.TracksSlowDriftRampWithBoundedLag).
    // @relation(CAT-ASYNC-SERVO-005, scope=function)
    TEST(async_tracking, TheServoFollowsASlowDriftWithinAFrame) {
        plant p;
        for (double t = 0.0; t < 5.0; t += k_dt) {
            p.step(0.0);
        }
        ASSERT_TRUE(p.locked());
        double worst = 0.0;
        double eps   = 0.0;
        for (double t = 0.0; t < 20.0; t += k_dt) {
            eps = 1e-6 * t;
            p.step(eps);
            if (t > 5.0) {
                worst = std::max(worst, p.error());
            }
        }
        std::printf("[ measured ] 1 ppm/s on the plant: the backlog at most %.4f frames from the target, the estimate "
                    "%+.3f ppm at %+.3f\n",
                    worst, p.estimate() * 1e6, eps * 1e6);
        EXPECT_TRUE(p.locked());
        EXPECT_LT(worst, 1.0);
        EXPECT_NEAR(p.estimate(), eps, 2e-6);
    }

    // A stage hands the estimate to the narrower one: from the moment it locks at +200 ppm, through
    // the promotion to quiet 2 s later, the backlog never leaves the lock threshold of one frame,
    // and it stays locked (Servo.BandwidthSwitchIsTransientFree).
    // @relation(CAT-ASYNC-SERVO-005, scope=function)
    TEST(async_tracking, AStageHandsOnWithoutATransient) {
        plant        p;
        const double eps = 200e-6;
        double       t   = 0.0;
        while (!p.locked() && t < 5.0) {
            p.step(eps);
            t += k_dt;
        }
        ASSERT_TRUE(p.locked());
        double worst = 0.0;
        for (double s = 0.0; s < 10.0; s += k_dt) {
            p.step(eps);
            worst = std::max(worst, p.error());
        }
        std::printf(
            "[ measured ] locked at %.3f s at +200 ppm; over the next 10 s the backlog at most %.4f frames from "
            "the target\n",
            t, worst);
        EXPECT_LT(worst, catenae::async_servo_spec{}.lock_threshold_frames);
        EXPECT_TRUE(p.locked());
    }

    // A dropout keeps the estimate, since the clocks have not changed, and a restart forgets it:
    // after 6 s at +250 ppm the estimate is within 2 ppm, within 5 ppm when it starts again from a
    // dropout, and exactly 0 from a restart (Servo.DropoutResetKeepsPpmEstimate).
    // @relation(CAT-ASYNC-004, scope=function)
    TEST(async_tracking, ADropoutKeepsTheEstimateAndARestartForgetsIt) {
        plant        p;
        const double eps = 250e-6;
        for (double t = 0.0; t < 6.0; t += k_dt) {
            p.step(eps);
        }
        ASSERT_NEAR(p.estimate(), eps, 2e-6);
        p.restart(true);
        EXPECT_FALSE(p.locked());
        EXPECT_NEAR(p.estimate(), eps, 5e-6);
        p.restart(false);
        EXPECT_EQ(p.estimate(), 0.0);
    }

#ifndef CATENAE_TEST_EMULATED
    // The two runs below are 45 s and 8 s a frame at a time through the converter in float: the
    // hosted legs' tests. The emulated legs see slips at full scale in the fixed formats
    // (tests/test_async_saturation.cpp).

    /// SampleRateTap's converter in these scenarios: a frame a push and a pull, a target of 48.
    template <typename S>
    using converter = catenae::async<S, 1, 256, 48, 1, catenae::async_balanced>;

    // The input clock drifts from 0 to +300 ppm over 30 s, 10 ppm a second (far faster than an
    // oscillator wanders), then holds for 15 s: once locked the converter never falls back to
    // acquisition, never underruns or resyncs, and ends within 5 ppm
    // (AsrcLock.TracksDriftRampWithoutUnlocking). The estimate where the ramp ends is printed: the
    // quiet loop follows a ramp from behind and passes it once it stops.
    // @relation(CAT-ASYNC-SERVO-006, scope=function)
    TEST(async_tracking, ADriftRampIsFollowedWithoutUnlocking) {
        const converter<float>      j{};
        sig::link<converter<float>> l(j, sig::pacing{k_rate, k_rate, 1, 1});
        bool                        ever_locked = false;
        bool                        unlocked    = false;
        double                      at_the_top  = 0.0;
        l.run(
            45.0, [](std::uint64_t, std::size_t) { return 0.0; },
            [](double t) { return 1.0 + 300e-6 * std::min(t, 30.0) / 30.0; },
            [&](const float*, std::size_t, std::size_t, double t) {
                const catenae::async_report r = l.report();
                if (sig::locked(r)) {
                    ever_locked = true;
                }
                else if (ever_locked) {
                    unlocked = true;
                }
                if (t <= 30.0) {
                    at_the_top = static_cast<double>(r.ppm);
                }
            });
        const catenae::async_report end = l.report();
        std::printf("[ measured ] 0 to +300 ppm in 30 s, then held: the estimate %+.2f ppm where the ramp ends, %+.2f "
                    "ppm 15 s later\n",
                    at_the_top, static_cast<double>(end.ppm));
        EXPECT_TRUE(ever_locked);
        EXPECT_FALSE(unlocked);
        EXPECT_EQ(end.underruns, 0u);
        EXPECT_EQ(end.resyncs, 0u);
        EXPECT_NEAR(static_cast<double>(end.ppm), 300.0, 5.0);
    }

    /// A 1 kHz sine at half scale through +500 ppm, where the read position passes a whole frame
    /// every 2,000 output frames: the largest second difference of the last 4 s of 8, over the
    /// largest a clean sine of that level has, A w^2.
    template <typename S>
    double worst_second_difference() {
        const converter<S>      j{};
        sig::link<converter<S>> l(j, sig::pacing{k_rate * (1.0 + 500e-6), k_rate, 1, 1});
        constexpr double        level = 0.5;
        const double            w     = 2.0 * sig::pi * 1000.0 / k_rate;
        std::vector<double>     tail;
        tail.reserve(192016);
        l.run(
            8.0, [w](std::uint64_t i, std::size_t) { return level * std::sin(w * static_cast<double>(i)); },
            [&](const S* out, std::size_t frames, std::size_t, double t) {
                if (t > 4.0) {
                    for (std::size_t n = 0; n < frames; ++n) {
                        tail.push_back(static_cast<double>(out[n]));
                    }
                }
            });
        EXPECT_GT(tail.size(), 100000u);
        EXPECT_EQ(l.report().underruns, 0u);
        double worst = 0.0;
        for (std::size_t n = 1; n + 1 < tail.size(); ++n) {
            worst = std::max(worst, std::fabs(tail[n + 1] - 2.0 * tail[n] + tail[n - 1]));
        }
        return worst / (level * w * w);
    }

    // A slip is exact: where the window moves a whole frame the output has no step. A sine's
    // second difference is at most A w^2, and a window out by a frame would pass it many times
    // over; SampleRateTap's bound is 1.5 times it (AsrcLock.WholeSampleSlipsAreGlitchFree).
    // @relation(CAT-ASYNC-RESAMPLER-005, scope=function)
    TEST(async_tracking, WholeFrameSlipsLeaveNoStep) {
        const double f = worst_second_difference<float>();
        const double d = worst_second_difference<double>();
        std::printf("[ measured ] 1 kHz through +500 ppm: the largest second difference %.4f (float) and %.4f (double) "
                    "of a clean sine's\n",
                    f, d);
        EXPECT_LT(f, 1.5);
        EXPECT_LT(d, 1.5);
    }
#endif // CATENAE_TEST_EMULATED

} // namespace
