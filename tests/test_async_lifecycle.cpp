/// @file test_async_lifecycle.cpp
/// @brief The asynchronous converter through what happens to it in service: a consumer that
/// stalls, a restart, a resync at a small target, calls of no frame, the fade-in in the fixed
/// formats, and the delay an impulse really takes.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's async/tests at 4496888: test_lock.cpp (RecoversFromConsumerStall),
// test_hardening.cpp (Reset.ConsumerResetRelocks, Resync.SmallSetpointRecovers,
// EdgeCalls.ZeroLengthAndOversized, FadeQ15.OutputRampsAfterFill) and test_latency.cpp
// (ImpulseDelayMatchesDesignedLatency), with their bounds. Each is asked of catenae's junction
// through push, pull, restart and report.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/async.h"
#include "catenae/async_bank.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "test_async_signal.h"

namespace {

    namespace sig = catenae_test::async_signal;
    using catenae::async_phase;

    constexpr double k_rate = 48000.0;

#ifndef CATENAE_TEST_EMULATED
    // The two runs below are 20 s and 10 s of 32-frame buffers in float: the hosted legs' tests.

    double silence(std::uint64_t, std::size_t) noexcept {
        return 0.0;
    }

    /// A converter that serves 32-frame pulls beside 32-frame pushes, as tests/test_async.cpp's.
    using blocks = catenae::async<float, 1, 1024, 32 + 32 + 8, 32, catenae::async_fast>;

    // The producer goes on while the consumer stops: 3,000 frames into a ring of 1,024. The ring
    // overruns; the next pull finds the backlog above the high water and drops it to the target, a
    // splice and not a dropout; and 10 s later the converter is locked again
    // (AsrcLock.RecoversFromConsumerStall).
    // @relation(CAT-ASYNC-004, scope=function)
    TEST(async_lifecycle, AConsumerStallResyncsAndLocksAgain) {
        const blocks      j{};
        sig::link<blocks> l(j, sig::pacing{k_rate * (1.0 + 100e-6), k_rate, 32, 32});
        l.run(10.0, silence, sig::unseen<float>);
        ASSERT_TRUE(sig::locked(l.report()));
        ASSERT_EQ(l.report().overruns, 0u);
        const std::array<float, 32> burst{};
        for (std::size_t pushed = 0; pushed < 3000; pushed += burst.size()) {
            static_cast<void>(j.push(l.state(), catenae::span<const float>(burst)));
        }
        EXPECT_GT(l.report().overruns, 0u);
        l.run(10.0, silence, sig::unseen<float>);
        const catenae::async_report end = l.report();
        EXPECT_TRUE(sig::locked(end));
        EXPECT_GE(end.resyncs, 1u);
        EXPECT_EQ(end.underruns, 0u);
    }

    // A restart from the consumer's side empties the converter, and it fills and locks again from
    // nothing within the 5 s it took the first time (Reset.ConsumerResetRelocks).
    // @relation(CAT-ASYNC-004, scope=function)
    TEST(async_lifecycle, ARestartLocksAgain) {
        const blocks      j{};
        sig::link<blocks> l(j, sig::pacing{k_rate * (1.0 + 200e-6), k_rate, 32, 32});
        l.run(5.0, silence, sig::unseen<float>);
        ASSERT_TRUE(sig::locked(l.report()));
        j.restart(l.state());
        EXPECT_EQ(l.report().phase, async_phase::filling);
        l.run(5.0, silence, sig::unseen<float>);
        EXPECT_TRUE(sig::locked(l.report()));
        EXPECT_EQ(l.report().underruns, 0u);
    }
#endif // CATENAE_TEST_EMULATED

    // A target below the 16 frames the resampler stages at a time: a resync leaves the staged
    // frames and what the ring holds down to the target, so the converter goes on paying out. In
    // SampleRateTap a resync at such a target once emptied the ring and it never left filling
    // again (Resync.SmallSetpointRecovers: its audit's finding F3).
    // @relation(CAT-ASYNC-004, scope=function)
    TEST(async_lifecycle, ASmallTargetRecoversFromAResync) {
        using small = catenae::async<float, 1, 256, 12, 2, catenae::async_fast>; // serves pulls of 2
        const small                j{};
        auto                       st = std::make_unique<small::state>();
        const std::array<float, 2> in{0.25f, 0.25f};
        std::array<float, 2>       out{};
        for (int i = 0; i < 100; ++i) { // fill, start, and settle
            static_cast<void>(j.push(*st, catenae::span<const float>(in)));
            static_cast<void>(j.pull(*st, catenae::span<float>(out)));
        }
        ASSERT_NE(j.report(*st).phase, async_phase::filling);
        for (int i = 0; i < 40; ++i) { // the consumer stalls: 80 frames above a high water of 56
            static_cast<void>(j.push(*st, catenae::span<const float>(in)));
        }
        std::size_t made = 0;
        for (int i = 0; i < 8; ++i) {
            static_cast<void>(j.push(*st, catenae::span<const float>(in)));
            made += j.pull(*st, catenae::span<float>(out));
        }
        EXPECT_GE(j.report(*st).resyncs, 1u);
        EXPECT_EQ(j.report(*st).underruns, 0u);
        EXPECT_GT(made, 6u * 2u); // SampleRateTap's bound: more than six of the eight pulls
        EXPECT_EQ(made, 8u * 2u); // and catenae's own: every one
    }

    /// Whether two reports are one, each word bit for bit.
    bool same_report(const catenae::async_report& a, const catenae::async_report& b) noexcept {
        return a.phase == b.phase && std::memcmp(&a.ppm, &b.ppm, sizeof a.ppm) == 0
               && std::memcmp(&a.fill_frames, &b.fill_frames, sizeof a.fill_frames) == 0 && a.underruns == b.underruns
               && a.overruns == b.overruns && a.resyncs == b.resyncs;
    }

    // A push and a pull of no frame are valid calls that take and give nothing: a converter that
    // gets one of each before every pull, through 500 ppm of offset, a fill and a lock, pays out
    // what its twin without them pays out, bit for bit, and reports the same
    // (EdgeCalls.ZeroLengthAndOversized; a pull above what the target serves is a boundary
    // failure here, async.RefusesWhatItsBoundaryNames).
    // @relation(CAT-ASYNC-003, scope=function)
    TEST(async_lifecycle, CallsOfNoFrameTakeAndGiveNothing) {
        using stereo = catenae::async<float, 2, 256, 48, 16, catenae::async_fast>; // serves pulls of 24
        const stereo              j{};
        auto                      hit  = std::make_unique<stereo::state>();
        auto                      twin = std::make_unique<stereo::state>();
        std::array<float, 2 * 16> in{};
        std::array<float, 2 * 16> out_hit{};
        std::array<float, 2 * 16> out_twin{};
        const double              in_rate = k_rate * (1.0 + 500e-6);
        double                    t_in = 0.0, t_out = 0.0;
        std::uint64_t             frame = 0;
        std::size_t               made  = 0;
#ifdef CATENAE_TEST_EMULATED
        constexpr double seconds = 0.6; // past the acquire stage's hold
#else
        constexpr double seconds = 4.0; // into the quiet stage
#endif
        while (t_out < seconds) {
            if (t_in <= t_out) {
                for (std::size_t f = 0; f < 16; ++f, ++frame) {
                    in[2 * f]     = static_cast<float>(0.5 * std::sin(0.13 * static_cast<double>(frame)));
                    in[2 * f + 1] = static_cast<float>(0.5 * std::cos(0.07 * static_cast<double>(frame)));
                }
                ASSERT_EQ(j.push(*hit, catenae::span<const float>(in)), j.push(*twin, catenae::span<const float>(in)));
                t_in += 16.0 / in_rate;
                continue;
            }
            ASSERT_EQ(j.push(*hit, catenae::span<const float>(in.data(), 0)), 0u);
            ASSERT_EQ(j.pull(*hit, catenae::span<float>(out_hit.data(), 0)), 0u);
            const std::size_t got = j.pull(*hit, catenae::span<float>(out_hit));
            ASSERT_EQ(j.pull(*twin, catenae::span<float>(out_twin)), got);
            ASSERT_EQ(std::memcmp(out_hit.data(), out_twin.data(), sizeof out_hit), 0) << "at " << t_out << " s";
            ASSERT_TRUE(same_report(j.report(*hit), j.report(*twin))) << "at " << t_out << " s";
            made += got;
            t_out += 16.0 / k_rate;
        }
        EXPECT_GT(made, static_cast<std::size_t>(0.9 * seconds * k_rate));
        EXPECT_TRUE(sig::locked(j.report(*hit)));
        EXPECT_EQ(j.report(*hit).underruns, 0u);
    }

    template <typename S>
    class async_lifecycle_fixed : public ::testing::Test {};

    using fixed_formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(async_lifecycle_fixed, fixed_formats, );

    // After a fill the output rises over 64 frames, in a fixed format by a rounded product: a
    // constant at half of one comes out attenuated at first (under a fifth of it), never steps
    // back by more than an LSB on the way up, and is at its level, within 1.3 % of it, 80 frames
    // on (FadeQ15.OutputRampsAfterFill: 3,300, 1 and 200 of 16,384 in q15).
    // @relation(CAT-ASYNC-004, scope=function)
    TYPED_TEST(async_lifecycle_fixed, TheFadeInRisesWithoutAStepBack) {
        using format = TypeParam;
        using value  = catenae::storage_t<format>;
        using link   = catenae::async<format, 1, 1024, 32 + 32 + 8, 32, catenae::async_balanced>;
        const link                j{};
        auto                      st    = std::make_unique<typename link::state>();
        const value               level = sig::to_storage<format>(0.5);
        std::array<value, 32>     in{};
        std::array<value, 32>     out{};
        std::vector<std::int64_t> made;
        in.fill(level);
        for (int i = 0; i < 400 && made.size() < 200; ++i) {
            static_cast<void>(j.push(*st, catenae::span<const value>(in)));
            const std::size_t n = j.pull(*st, catenae::span<value>(out));
            for (std::size_t k = 0; k < n; ++k) {
                made.push_back(out[k]);
            }
        }
        ASSERT_GE(made.size(), 200u);
        EXPECT_GT(made[0], 0);
        EXPECT_LT(made[0], level / 5);
        std::int64_t back = 0;
        for (std::size_t k = 1; k < 64; ++k) {
            back = std::max(back, made[k - 1] - made[k]);
        }
        EXPECT_LE(back, 1) << "LSBs";
        EXPECT_NEAR(static_cast<double>(made[80]), static_cast<double>(level),
                    static_cast<double>(level) * 200.0 / 16384.0);
    }

    // The delay is the card's: an impulse pushed once the converter runs comes out, its peak
    // refined by a parabola through its neighbours, at the nominal latency (the target and the
    // bank's group delay, 48 + 23.998 frames) within the 2.5 frames SampleRateTap allows its own
    // (the two clocks' events interleave within a frame), which is inside the range the junction
    // states, a push and the margin (Latency.ImpulseDelayMatchesDesignedLatency).
    // @relation(CAT-ASYNC-004, scope=function)
    TEST(async_lifecycle, AnImpulseArrivesAtTheNominalLatency) {
        using mono = catenae::async<float, 1, 256, 48, 1>;
        const mono      j{};
        sig::link<mono> l(j, sig::pacing{k_rate, k_rate, 1, 1});
#ifdef CATENAE_TEST_EMULATED
        constexpr std::uint64_t at      = 4800; // 0.1 s in: running, the fade-in over
        constexpr double        seconds = 0.3;
#else
        constexpr std::uint64_t at      = 24000; // SampleRateTap's: 0.5 s in
        constexpr double        seconds = 1.2;
#endif
        std::vector<float> out;
        out.reserve(static_cast<std::size_t>(seconds * k_rate) + 16);
        l.run(
            seconds, [](std::uint64_t i, std::size_t) { return i == at ? 1.0 : 0.0; },
            [&out](const float* frame, std::size_t, std::size_t, double) { out.push_back(frame[0]); });
        std::size_t peak = 0;
        for (std::size_t n = 0; n < out.size(); ++n) {
            if (std::fabs(out[n]) > std::fabs(out[peak])) {
                peak = n;
            }
        }
        ASSERT_GT(std::fabs(out[peak]), 0.5f);
        ASSERT_GT(peak, 0u);
        ASSERT_LT(peak + 1, out.size());
        const double                    y0       = static_cast<double>(out[peak - 1]);
        const double                    y1       = static_cast<double>(out[peak]);
        const double                    y2       = static_cast<double>(out[peak + 1]);
        const double                    refine   = 0.5 * (y0 - y2) / (y0 - 2.0 * y1 + y2);
        const double                    measured = static_cast<double>(peak) + refine - static_cast<double>(at);
        const catenae::junction_latency latency  = j.latency(l.state());
        std::printf("[ measured ] an impulse's delay: %.3f frames, the nominal latency %.3f (range %.0f)\n", measured,
                    static_cast<double>(latency.nominal), static_cast<double>(latency.range));
        EXPECT_NEAR(measured, static_cast<double>(latency.nominal), 2.5);
        EXPECT_LE(std::fabs(measured - static_cast<double>(latency.nominal)), static_cast<double>(latency.range));
    }


    /// A frame pushed and a frame pulled through two locals, the call a sample loop makes.
    template <typename S>
    S one_frame(const catenae::async<S, 1, 256, 48, 1, catenae::async_balanced>&           j,
                typename catenae::async<S, 1, 256, 48, 1, catenae::async_balanced>::state& st, S x) {
        static_cast<void>(j.push(st, catenae::span<const S>(&x, 1)));
        S y = S(1);
        static_cast<void>(j.pull(st, catenae::span<S>(&y, 1)));
        return y;
    }


    // A frame at a time through locals is silence while the junction fills: 40 frames against a
    // target of 48. The shape is the test as much as the value: inlined at -O3, GCC 13 warned in
    // the resampler's float dot that a fifth partial sum would be reached
    // (-Waggressive-loop-optimizations), an error in a build that holds warnings to be errors, as
    // this one does.
    // @relation(CAT-ASYNC-004, scope=function)
    TEST(async_lifecycle, AFrameAtATimeThroughLocalsIsSilenceWhileItFills) {
        const catenae::async<float, 1, 256, 48, 1, catenae::async_balanced>  jf{};
        const catenae::async<double, 1, 256, 48, 1, catenae::async_balanced> jd{};
        auto sf = std::make_unique<catenae::async<float, 1, 256, 48, 1, catenae::async_balanced>::state>();
        auto sd = std::make_unique<catenae::async<double, 1, 256, 48, 1, catenae::async_balanced>::state>();
        for (int n = 0; n < 40; ++n) {
            EXPECT_EQ(one_frame<float>(jf, *sf, 0.5f), 0.0f) << "frame " << n;
            EXPECT_EQ(one_frame<double>(jd, *sd, 0.5), 0.0) << "frame " << n;
        }
    }

} // namespace
