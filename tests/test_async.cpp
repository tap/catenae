/// @file test_async.cpp
/// @brief The asynchronous converter (catenae/async.h): its contract, its behaviours, and its lock
/// with pushes of whole buffers and behind `fed_by`, as two clocks on one thread (tests/test_async_sim.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/async.h"
#include "catenae/chain.h"
#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/fed_by.h"
#include "catenae/junction_traits.h"
#include "catenae/steady.h"
#include "catenae_fixtures/stages.h"
#include "catenae_test/check_trap.h"
#include "test_async_sim.h"

// The test's own toy stage: 1:3, each frame written three times. With the fixtures' down2_first,
// a chain by 3/2 (CF's).
namespace async_test_fixture {

    template <std::size_t Ch>
    class up3_toy {
      public:
        using input_port  = catenae::port<float, Ch>;
        using output_port = catenae::port<float, Ch>;
        static constexpr catenae::ratio rate_ratio{3, 1};
        static constexpr std::size_t    input_group = 1;
        static constexpr catenae::ratio max_shortfall{0, 1};
        static constexpr catenae::ratio max_lead{0, 1};
        static constexpr std::size_t    output_quantum    = 3;
        static constexpr bool           is_in_place       = false;
        static constexpr bool           has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{1, 1};
        static constexpr bool           rests_at_zero = true;

        struct state {};

        using workspace = catenae::no_workspace;

        std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                for (std::size_t copy = 0; copy < 3; ++copy) {
                    for (std::size_t c = 0; c < Ch; ++c) {
                        out[(3 * frame + copy) * Ch + c] = in[frame * Ch + c];
                    }
                }
            }
            return 3 * frames;
        }

        static constexpr std::size_t outputs_for(const state&, std::size_t n) noexcept {
            return 3 * n;
        }

        static constexpr std::size_t frames_needed(const state&, std::size_t k) noexcept {
            return (k + 2) / 3;
        }

        static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
            return 3 * n;
        }

        catenae::stage_latency latency() const noexcept {
            return {1.0f, 0.0f};
        }

        std::size_t tail_frames() const noexcept {
            return 0;
        }

        std::size_t practical_tail_frames() const noexcept {
            return 0;
        }

        float flush_residue() const noexcept {
            return 0.0f;
        }
    };

} // namespace async_test_fixture


namespace catenae {

    template <std::size_t Ch>
    struct is_stage<async_test_fixture::up3_toy<Ch>> : std::true_type {};

} // namespace catenae


namespace {

    namespace sim = catenae_test::async_sim;
    using catenae::operator|;
    using catenae::async_phase;

    /// A converter whose target serves pulls of `Pull` frames beside pushes of `Push`.
    template <std::size_t Pull, std::size_t Push, typename S = float, std::size_t Ch = 1>
    using sized = catenae::async<S, Ch, 1024, Pull + Push + 8, Push, catenae::async_fast>;

    // Each run's length, and how near the truth the estimate is held. The float arithmetic is the
    // same on every target (IEEE, contraction off), so the hosted legs run 30 s and hold the
    // estimate within 1 ppm over the whole beats in the last 12 s; under an emulator, where a
    // soft-float core takes minutes for that, a run is 10 s, the last 5 s within 50 ppm: where
    // pushes and pulls are commensurate the backlog shows the drift only once a beat, and at 10 s
    // the estimate is still 38 ppm from the truth (measured on the M4 under QEMU).
#ifdef CATENAE_TEST_EMULATED
    constexpr double k_seconds = 10.0;
    constexpr double k_window  = 5.0;
    constexpr double k_within  = 50.0;
#else
    constexpr double k_seconds = 30.0;
    constexpr double k_window  = 12.0;
    constexpr double k_within  = 1.0;
#endif

    /// The estimate averaged over the whole beats in the window.
    double whole_beats(std::size_t push, double ppm) {
        const double beat = sim::beat_seconds(push, ppm);
        return beat < k_window ? beat * std::floor(k_window / beat) : k_window;
    }

    template <std::size_t Pull, std::size_t Push>
    sim::outcome run(const std::vector<std::size_t>& pulls, double ppm) {
        constexpr sized<Pull, Push> j{};
        return sim::direct(j, Push, pulls, ppm, k_seconds, whole_beats(Push, ppm));
    }

    // F1, decided: 32-frame pushes beside pulls whose pattern beats fast against them. Each
    // locks within 5 s at +200 and -200 ppm, with no underrun, and once locked the backlog a pull
    // sees stays within a push and the margin of the target (the card's latency range).
    // @relation(CAT-ASYNC-001, scope=function)
    TEST(async, LocksWithBlockPushesAndAnyFastBeat) {
        for (const double ppm : {200.0, -200.0}) {
            EXPECT_TRUE(sim::locks(run<24, 32>({24}, ppm), ppm, 5.0, k_within, 32.0 + 8.0)) << "24, " << ppm;
            EXPECT_TRUE(sim::locks(run<25, 32>({25}, ppm), ppm, 5.0, k_within, 32.0 + 8.0)) << "25, " << ppm;
            EXPECT_TRUE(sim::locks(run<26, 32>({26}, ppm), ppm, 5.0, k_within, 32.0 + 8.0)) << "26, " << ppm;
            EXPECT_TRUE(sim::locks(run<48, 32>({48}, ppm), ppm, 5.0, k_within, 32.0 + 8.0)) << "48, " << ppm;
            EXPECT_TRUE(sim::locks(run<26, 32>({26, 25}, ppm), ppm, 5.0, k_within, 32.0 + 8.0)) << "26/25, " << ppm;
            EXPECT_TRUE(sim::locks(run<43, 32>({43, 42}, ppm), ppm, 5.0, k_within, 32.0 + 8.0)) << "43/42, " << ppm;
            EXPECT_TRUE(sim::locks(run<32, 32>({32}, ppm), ppm, 5.0, k_within, 32.0 + 8.0)) << "32, " << ppm;
            EXPECT_TRUE(sim::locks(run<32, 1>({32}, ppm), ppm, 5.0, k_within, 32.0 + 8.0)) << "frame pushes, " << ppm;
        }
    }

    // The card's limit, pinned: where pulls and pushes repeat only every few thousand frames (31
    // beside 32: 992 frames), it stays in acquisition; the backlog is served and the estimate is
    // right on average. And at 1,000 ppm with pushes of whole buffers, 32 beside 32, it locks within 5 s
    // and stays locked, its estimate over whole beats within 5 ppm.
    // @relation(CAT-ASYNC-001, CAT-ASYNC-008, scope=function)
    TEST(async, ASlowBeatKeepsItAcquiringAndAFarClockLocks) {
        const sim::outcome slow = run<31, 32>({31}, 200.0);
        EXPECT_EQ(slow.end.phase, async_phase::acquire);
        EXPECT_EQ(slow.end.underruns + slow.end.overruns + slow.end.resyncs, 0u);
        EXPECT_NEAR(slow.mean_ppm, 200.0, 5.0);
        for (const double ppm : {1000.0, -1000.0}) {
            const sim::outcome far = run<32, 32>({32}, ppm);
            EXPECT_TRUE(sim::locks(far, ppm, 5.0, 5.0, 32.0 + 8.0)) << ppm;
            std::printf(
                "[ measured ] 32 beside 32 at %+.0f ppm: locked at %.2f s, estimate %+.2f ppm over whole beats\n", ppm,
                far.locked_at, far.mean_ppm);
        }
    }

#ifndef CATENAE_TEST_EMULATED
    // The card's last limit, pinned where a run is long enough to reach the quiet stage (hosted):
    // where a push and a pull are whole buffers that beat slowly, the backlog a pull sees steps by
    // the largest count of frames that divides both, once a beat, and the estimate follows the step. 48 beside
    // 64 at 200 ppm (16 frames every 1.67 s) swings it by tens of ppm, and 32 beside 32 (32 frames
    // every 3.33 s) by over a hundred; locked, served, and right over whole beats all the same.
    // @relation(CAT-ASYNC-001, CAT-ASYNC-009, scope=function)
    TEST(async, WholePushesThatBeatSlowlyMoveTheEstimate) {
        for (const double ppm : {200.0, -200.0}) {
            const sim::outcome usb = run<64, 48>({64}, ppm);
            EXPECT_TRUE(sim::locks(usb, ppm, 5.0, k_within, 48.0 + 8.0)) << "48 beside 64, " << ppm;
            std::printf("[ measured ] 48 beside 64 at %+.0f ppm: estimate %+.2f to %+.2f ppm\n", ppm, usb.low_ppm,
                        usb.high_ppm);
            EXPECT_LE(std::fabs(usb.low_ppm - ppm), 25.0) << ppm;
            EXPECT_LE(std::fabs(usb.high_ppm - ppm), 25.0) << ppm;
            const sim::outcome even = run<32, 32>({32}, ppm);
            std::printf("[ measured ] 32 beside 32 at %+.0f ppm: estimate %+.2f to %+.2f ppm\n", ppm, even.low_ppm,
                        even.high_ppm);
            EXPECT_LE(std::fabs(even.low_ppm - ppm), 150.0) << ppm;
            EXPECT_LE(std::fabs(even.high_ppm - ppm), 150.0) << ppm;
            EXPECT_GE(even.high_ppm - even.low_ppm, 50.0) << ppm; // it does follow the beat
        }
    }
#endif

    constexpr auto block_128  = catenae::chain(catenae_fixtures::segmented_stage<2, 128>{});
    constexpr auto up_by_4    = catenae_fixtures::up2_toy<2>{} | catenae_fixtures::up2_toy<2>{};
    constexpr auto by_3_2     = async_test_fixture::up3_toy<2>{} | catenae_fixtures::down2_first<2>{};
    constexpr auto steady_128 = catenae::chain(
        catenae::steady<catenae_fixtures::segmented_stage<2, 128>>(catenae_fixtures::segmented_stage<2, 128>{}));

    /// A stereo converter whose target serves `fed_by`'s largest pull behind `C` at `MaxRequest`.
    template <typename C, std::size_t MaxRequest>
    using behind = catenae::async<float, 2, 1024,
                                  catenae::fed_by_workspace<std::remove_cv_t<C>, MaxRequest>::largest_pull + 32 + 8, 32,
                                  catenae::async_fast>;

    constexpr double k_any = 1e9; // no bound on the backlog's breath

    template <std::size_t MaxRequest, typename C>
    sim::outcome fed(const C& chain, std::size_t request, std::size_t push, double ppm) {
        constexpr behind<C, MaxRequest> j{};
        return sim::through<MaxRequest>(j, chain, request, push, ppm, k_seconds, whole_beats(push, ppm));
    }

    // CF's patterns, behind fed_by: a segmented stage of 128 frames at 64-frame requests (pulls of
    // 128 and none), chains by 4 and by 3/2 that leave a holdover (26 and 25, 43 and 42), and the
    // segmented stage in steady<> at 160; and the card's limit, the segmented stage bare at 160.
    // The backlog is sampled before every request, those that pull nothing among them, so it is not
    // held to the latency's range here (across a junction latency composes as nominal only, PLAN.md
    // 6.1).
    // @relation(CAT-ASYNC-002, CAT-ASYNC-008, scope=function)
    TEST(async, LocksBehindFedByAtTheFitPatterns) {
        for (const double ppm : {200.0, -200.0}) {
            EXPECT_TRUE(sim::locks(fed<64>(block_128, 64, 32, ppm), ppm, 5.0, k_within, k_any))
                << "segmented stage at 64, " << ppm;
            EXPECT_TRUE(sim::locks(fed<102>(up_by_4, 102, 32, ppm), ppm, 5.0, k_within, k_any))
                << "by 4 at 102, " << ppm;
            EXPECT_TRUE(sim::locks(fed<64>(by_3_2, 64, 32, ppm), ppm, 5.0, k_within, k_any)) << "by 3/2 at 64, " << ppm;
            EXPECT_TRUE(sim::locks(fed<160>(steady_128, 160, 32, ppm), ppm, 5.0, k_within, k_any))
                << "steady at 160, " << ppm;
            // Bare, the segmented stage at 160-frame requests pulls 256, 128, 128, 128: served, but at +200
            // ppm it never leaves acquisition (F1; the card's answer is steady<>).
            const sim::outcome bare = fed<160>(block_128, 160, 32, ppm);
            EXPECT_EQ(bare.end.underruns + bare.end.overruns + bare.end.resyncs, 0u) << ppm;
            if (ppm > 0.0) {
                EXPECT_EQ(bare.end.phase, async_phase::acquire);
            }
        }
    }

    // The step from the estimate is the cast's value, toward zero, at every float in [-0.15, 0.15]
    // stepped by the ulp's multiples and at its edges.
    // @relation(CAT-ASYNC-007, scope=function)
    TEST(async, TheStepIsTheEstimateTimes2To64) {
        std::uint32_t mismatches = 0;
        std::uint32_t tried      = 0;
#ifdef CATENAE_TEST_EMULATED
        constexpr float k_ratio = 1.001f; // a tenth of the floats, in emulation
#else
        constexpr float k_ratio = 1.0001f;
#endif
        for (float x = 1e-30f; x < 0.15f; x = x * k_ratio + 1e-38f) {
            for (const float v : {x, -x, std::nextafter(x, 1.0f), -std::nextafter(x, 1.0f)}) {
                const auto want = static_cast<std::int64_t>(v * 0x1p64f);
                mismatches += catenae::detail::async_q64(v) == want ? 0u : 1u;
                ++tried;
            }
        }
        EXPECT_EQ(catenae::detail::async_q64(0.0f), 0);
        EXPECT_EQ(catenae::detail::async_q64(-0.0f), 0);
        EXPECT_EQ(catenae::detail::async_q64(1.5e-3f), static_cast<std::int64_t>(1.5e-3f * 0x1p64f));
        // Defined for every float: the largest step of its sign from 2^-1 up, and 0 for a NaN.
        constexpr std::int64_t k_most = std::numeric_limits<std::int64_t>::max();
        EXPECT_EQ(catenae::detail::async_q64(std::nextafter(0.5f, 0.0f)), 0x7fffff8000000000);
        EXPECT_EQ(catenae::detail::async_q64(0.5f), k_most);
        EXPECT_EQ(catenae::detail::async_q64(-0.5f), -k_most);
        EXPECT_EQ(catenae::detail::async_q64(3.0e38f), k_most);
        EXPECT_EQ(catenae::detail::async_q64(-std::numeric_limits<float>::infinity()), -k_most);
        EXPECT_EQ(catenae::detail::async_q64(std::numeric_limits<float>::quiet_NaN()), 0);
        EXPECT_GT(tried, 100000u);
        EXPECT_EQ(mismatches, 0u);
    }

    using stereo = catenae::async<float, 2, 1024, 200, 64>; // serves pulls of up to 128 beside pushes of 64

    // The contract: junction_traits reads every member; the state is plain storage at rest when
    // zero; the configuration is a constant; serves is the card's arithmetic.
    // @relation(CAT-ASYNC-003, scope=function)
    TEST(async, MeetsTheJunctionContract) {
        using traits = catenae::junction_traits<stereo>;
        static_assert(traits::clocking == catenae::clocks::independent, "two clocks");
        static_assert(traits::rate_ratio.up == 1 && traits::rate_ratio.down == 1, "nominally 1:1");
        static_assert(traits::capacity_frames == 1024 && stereo::largest_pull == 128, "200 - 64 - 8");
        static_assert(catenae::detail::k_is_plain_storage<stereo::state>, "plain storage");
        static_assert(std::is_trivially_copyable<stereo>::value, "a configuration copies");
        static_assert(traits::serves(128, 1) && traits::serves(128, 7) && !traits::serves(129, 1), "128 + 64 + 8");
        static_assert(!traits::serves(1, 0) && !traits::serves(0, 1), "a quantum and a pull");
        static_assert(stereo::high_water_frames == 600, "max(3 x 200, 2 x 200 + 48)");
        static_assert(!catenae::holds_view<stereo>::value, "a ROM bank: nothing viewed");
        using made = catenae::async<float, 1, 256, 48, 16, catenae::async_bank_design<float, 4, 8>>;
        static_assert(catenae::holds_view<made>::value, "a made bank is viewed: no mailbox carries it");
        // Each format is a junction.
        static_assert(catenae::junction_traits<catenae::async<double, 2, 1024, 200, 64>>::capacity_frames == 1024, "");
        static_assert(catenae::junction_traits<catenae::async<catenae::q15, 2, 1024, 200, 64>>::capacity_frames == 1024,
                      "");
        static_assert(catenae::junction_traits<catenae::async<catenae::q31, 2, 1024, 200, 64>>::capacity_frames == 1024,
                      "");
        static_assert(
            catenae::junction_traits<catenae::async<catenae::q4_27, 2, 1024, 200, 64>>::capacity_frames == 1024, "");

        CATENAE_CONSTINIT static const stereo  j{};
        CATENAE_CONSTINIT static stereo::state shared{}; // zero: at rest, in .bss
        EXPECT_FLOAT_EQ(j.tolerance_ppm(), 1000.0f);
        const catenae::async_report r = j.report(shared);
        EXPECT_EQ(r.phase, async_phase::filling);
        EXPECT_EQ(r.underruns + r.overruns + r.resyncs, 0u);
        const catenae::junction_latency latency = j.latency(shared);
        EXPECT_FLOAT_EQ(latency.nominal, 200.0f + 12287.0f / 512.0f); // the target and the bank's group delay
        EXPECT_FLOAT_EQ(latency.range, 64.0f + 8.0f);
    }

    // A push above Push, a pull above what the target serves, and input that is not whole frames
    // reach the handler.
    // @relation(CAT-ASYNC-003, scope=function)
    TEST(async, RefusesWhatItsBoundaryNames) {
        const stereo                  j{};
        auto                          st = std::make_unique<stereo::state>();
        std::array<float, 2 * 129>    big{};
        std::array<float, 2 * 64 + 1> odd{};
        CATENAE_EXPECT_CHECK(catenae::check::push_too_large,
                             static_cast<void>(j.push(*st, catenae::span<const float>(big.data(), 2 * 65))));
        CATENAE_EXPECT_CHECK(catenae::check::input_not_whole_frames,
                             static_cast<void>(j.push(*st, catenae::span<const float>(odd))));
        CATENAE_EXPECT_CHECK(catenae::check::pull_too_large,
                             static_cast<void>(j.pull(*st, catenae::span<float>(big.data(), 2 * 129))));
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(j.pull(*st, catenae::span<float>(big.data(), 2 * 128))));
        CATENAE_EXPECT_CHECK(catenae::check::input_not_whole_frames,
                             static_cast<void>(j.pull(*st, catenae::span<float>(odd))));
    }

    // from_spec() is the servo's: a constant expression, its statuses.
    // @relation(CAT-ASYNC-SERVO-001, scope=function)
    TEST(async, MakeIsTheServosAndAConstant) {
        constexpr auto at_48k = stereo::from_spec(catenae::async_servo_spec{});
        static_assert(at_48k.has_value(), "the defaults at 48 kHz");
        constexpr stereo by_default{};
        constexpr float  made  = at_48k->servo().kp(catenae::async_stage::acquire);
        constexpr float  fixed = by_default.servo().kp(catenae::async_stage::acquire);
        static_assert(!(made < fixed) && !(made > fixed), "the default is from_spec at 48 kHz");
        catenae::async_servo_spec spec{};
        spec.damping = 0.0;
        EXPECT_EQ(stereo::from_spec(spec).error(), catenae::status::invalid_argument);
        spec                         = {};
        spec.unlock_threshold_frames = spec.lock_threshold_frames;
        EXPECT_EQ(stereo::from_spec(spec).error(), catenae::status::invalid_argument);
        spec                   = {};
        spec.max_deviation_ppm = 100001.0;
        EXPECT_EQ(stereo::from_spec(spec).error(), catenae::status::invalid_argument);
        EXPECT_EQ(stereo::from_spec(catenae::async_servo_spec{}.with_rate_hz(std::numeric_limits<double>::quiet_NaN()))
                      .error(),
                  catenae::status::invalid_argument);
        EXPECT_EQ(stereo::from_spec(catenae::async_servo_spec{}.with_rate_hz(-48000.0)).error(),
                  catenae::status::invalid_argument);
        EXPECT_EQ(stereo::from_spec(catenae::async_servo_spec{}.with_rate_hz(90.0)).error(),
                  catenae::status::out_of_range); // 50 Hz is past half of 90
        EXPECT_TRUE(stereo::from_spec(catenae::async_servo_spec{}.with_rate_hz(101.0)).has_value());
        // A hold that rounds to no frame has no mean to hand the next stage (the audit of
        // 2026-12-01, finding 5): 1e-6 s at 48 kHz is 0.048 of a frame. Half a frame rounds to one.
        spec                   = {};
        spec.lock_hold_seconds = 1e-6;
        EXPECT_EQ(stereo::from_spec(spec).error(), catenae::status::out_of_range);
        spec                    = {};
        spec.quiet_hold_seconds = 1e-6;
        EXPECT_EQ(stereo::from_spec(spec).error(), catenae::status::out_of_range);
        spec                   = {};
        spec.lock_hold_seconds = 0.5 / 48000.0;
        EXPECT_EQ(stereo::from_spec(spec)->servo().hold_frames(catenae::async_stage::acquire), 1u);
        spec                   = {};
        spec.max_deviation_ppm = 100000.0;
        EXPECT_FLOAT_EQ(stereo::from_spec(spec)->tolerance_ppm(), 100000.0f);
    }

    // The gains are the card's: Kp = 2 zeta w / rate, Ki = (w / rate)^2, a pole exp(-2 pi f /
    // rate), the clamp 1.5 times the deviation, the unlock threshold widened by half a push, the
    // holds in frames.
    // @relation(CAT-ASYNC-SERVO-001, scope=function)
    TEST(async, TheServosGainsAreTheCards) {
        constexpr double           pi = 3.14159265358979323846;
        const catenae::async_servo s  = stereo{}.servo();
        using catenae::async_stage;
        EXPECT_FLOAT_EQ(s.kp(async_stage::acquire), static_cast<float>(2.0 * 2.0 * pi * 10.0 / 48000.0));
        EXPECT_FLOAT_EQ(s.kp(async_stage::quiet), static_cast<float>(2.0 * 2.0 * pi * 0.05 / 48000.0));
        EXPECT_FLOAT_EQ(s.ki(async_stage::track), static_cast<float>(std::pow(2.0 * pi * 1.0 / 48000.0, 2.0)));
        EXPECT_FLOAT_EQ(s.pole(async_stage::acquire), static_cast<float>(std::exp(-2.0 * pi * 50.0 / 48000.0)));
        EXPECT_FLOAT_EQ(s.pole(async_stage::quiet), static_cast<float>(std::exp(-2.0 * pi * 0.5 / 48000.0)));
        EXPECT_FLOAT_EQ(s.limit(), 1.5e-3f);
        EXPECT_FLOAT_EQ(s.lock_threshold(), 1.0f);
        EXPECT_FLOAT_EQ(s.unlock_threshold(), 24.0f + 32.0f);
        EXPECT_EQ(s.hold_frames(async_stage::acquire), 24000u);
        EXPECT_EQ(s.hold_frames(async_stage::track), 96000u);
    }

    // At a constant error the loop moves as the card states, a pull of n frames as n pulls of
    // one, and the estimate stays within its clamp.
    // @relation(CAT-ASYNC-SERVO-002, scope=function)
    TEST(async, TheServoMovesAsTheCardStates) {
        const catenae::async_servo s = stereo{}.servo();
        using catenae::async_stage;
        catenae::async_servo_state a{};
        catenae::detail::async_servo_restart(s, a, false, 100.0f);
        // An error of +2 frames, the acquire stage: the estimate is Kp e + Ki n e after one update.
        // The backlog is a float near 100: the error resolves to its ulp, 7.6e-6 frames.
        const float e1   = catenae::detail::async_servo_update(s, a, 100.0f, 102.0f, 1);
        const float k    = 1.0f - s.pole(async_stage::acquire); // the smoother's step over one frame
        const float want = s.kp(async_stage::acquire) * 2.0f * k + s.ki(async_stage::acquire) * 2.0f * k;
        EXPECT_NEAR(e1, want, want * 1e-3f);
        // A pull of 64 moves the smoothers as 64 pulls of one, within float's rounding.
        catenae::async_servo_state one{};
        catenae::async_servo_state many{};
        catenae::detail::async_servo_restart(s, one, false, 100.0f);
        catenae::detail::async_servo_restart(s, many, false, 100.0f);
        static_cast<void>(catenae::detail::async_servo_update(s, many, 100.0f, 110.0f, 64));
        for (int i = 0; i < 64; ++i) {
            catenae::async_servo_state probe = one;
            static_cast<void>(catenae::detail::async_servo_update(s, probe, 100.0f, 110.0f, 1));
            one.fast     = probe.fast;
            one.quiet[0] = probe.quiet[0];
            one.quiet[1] = probe.quiet[1];
            one.quiet[2] = probe.quiet[2];
        }
        EXPECT_NEAR(many.fast, one.fast, 1e-4f);
        EXPECT_NEAR(many.quiet[2], one.quiet[2], 1e-4f);
        // A huge error pins the estimate and the integrator at the clamp, never past it.
        catenae::async_servo_state far{};
        catenae::detail::async_servo_restart(s, far, false, 100.0f);
        for (int i = 0; i < 1000; ++i) {
            const float e = catenae::detail::async_servo_update(s, far, 100.0f, 1000.0f, 64);
            EXPECT_LE(e, s.limit());
            EXPECT_LE(far.integral, s.limit());
        }
        EXPECT_FLOAT_EQ(far.estimate, s.limit());
    }

    // An update of no frame, the first after a restart, holds nothing and averages nothing: the
    // hold's mean stays a number (it was 0 / 0 there, replaced before it was read, and raised the
    // invalid flag).
    // @relation(CAT-ASYNC-003, scope=function)
    TEST(async, AnUpdateOfNoFrameAveragesNothing) {
        const catenae::async_servo s = stereo{}.servo();
        catenae::async_servo_state st{};
        catenae::detail::async_servo_restart(s, st, false, 100.0f);
        const float estimate = catenae::detail::async_servo_update(s, st, 100.0f, 100.0f, 0);
        EXPECT_TRUE(std::isfinite(estimate));
        EXPECT_TRUE(std::isfinite(st.average));
        EXPECT_EQ(st.held, 0u);
        EXPECT_EQ(st.stage, catenae::async_stage::acquire);
    }

    // The stages: a backlog at the target holds acquire for its 0.5 s, then track for its 2 s,
    // then quiet; an error past the unlock threshold falls back.
    // @relation(CAT-ASYNC-SERVO-003, scope=function)
    TEST(async, TheServosStagesAdvanceAndFallBack) {
        const catenae::async_servo s = stereo{}.servo();
        using catenae::async_stage;
        catenae::async_servo_state st{};
        catenae::detail::async_servo_restart(s, st, false, 200.0f);
        std::uint32_t frames = 0;
        while (st.stage == async_stage::acquire && frames < 48000u) {
            static_cast<void>(catenae::detail::async_servo_update(s, st, 200.0f, 200.0f, 64));
            frames += 64;
        }
        EXPECT_EQ(st.stage, async_stage::track);
        EXPECT_EQ(frames, 24000u); // 375 pulls of 64: the 24,000-frame hold
        frames = 0;
        while (st.stage == async_stage::track && frames < 200000u) {
            static_cast<void>(catenae::detail::async_servo_update(s, st, 200.0f, 200.0f, 64));
            frames += 64;
        }
        EXPECT_EQ(st.stage, async_stage::quiet);
        EXPECT_EQ(frames, 96000u);
        // An error past 24 + 32 frames on the quiet cascade: back to track.
        while (st.stage == async_stage::quiet) {
            static_cast<void>(catenae::detail::async_servo_update(s, st, 200.0f, 300.0f, 64));
        }
        EXPECT_EQ(st.stage, async_stage::track);
        EXPECT_GT(st.quiet[2] - 200.0f, 56.0f);
        // And on the track smoother: back to acquire.
        static_cast<void>(catenae::detail::async_servo_update(s, st, 200.0f, 300.0f, 64));
        EXPECT_EQ(st.stage, async_stage::acquire);
    }

    /// One converter run by hand: a stereo ramp pushed, pulls taken, at a nominal clock.
    struct bench {
        using link = catenae::async<float, 2, 256, 48, 16, catenae::async_fast>; // serves pulls of 24
        link                         j{};
        std::unique_ptr<link::state> st = std::make_unique<link::state>();
        std::array<float, 2 * 16>    in{};
        std::array<float, 2 * 24>    out{};

        std::size_t push(std::size_t frames = 16, float level = 0.5f) {
            in.fill(level);
            return j.push(*st, catenae::span<const float>(in.data(), 2 * frames));
        }

        std::size_t pull() {
            return j.pull(*st, catenae::span<float>(out));
        }
    };

    // Filling pays out silence until the backlog holds the target and the bank's 32 taps; the
    // start discards what is above them and fades in over 64 frames.
    // @relation(CAT-ASYNC-004, scope=function)
    TEST(async, FillsThenFadesIn) {
        bench b;
        while (b.st->head < 48 + 32 - 16) {
            ASSERT_EQ(b.push(), 16u);
            ASSERT_EQ(b.pull(), 0u); // silence while filling
            EXPECT_TRUE(std::all_of(b.out.begin(), b.out.end(), [](float v) { return v <= 0.0f && v >= 0.0f; }));
        }
        for (int i = 0; i < 4; ++i) { // the producer runs ahead: 64 frames above the target and a window
            ASSERT_EQ(b.push(), 16u);
        }
        ASSERT_EQ(b.pull(), 24u);
        EXPECT_EQ(b.j.report(*b.st).phase, async_phase::acquire);
        // The start kept the target and a window, then primed: the backlog is the target, less
        // what the first pull read.
        EXPECT_NEAR(sim::backlog<bench::link>(*b.st), 48.0 - 24.0, 1.0);
        // The first frames rise from zero: frame k carries k / 64 of the 0.5 the window holds.
        EXPECT_NEAR(b.out[0], 0.5f / 64.0f, 1e-4f);
        EXPECT_NEAR(b.out[2 * 23], 0.5f * 24.0f / 64.0f, 1e-4f);
        EXPECT_LT(b.out[0], b.out[2 * 23]);
    }

    // An underrun pays out what there is and silence, counts once, and fills again; an overrun
    // keeps what fits and counts once; a backlog above the high water drops to the target and
    // counts a resync. restart forgets; reset is all zero.
    // @relation(CAT-ASYNC-004, scope=function)
    TEST(async, CountsUnderrunsOverrunsAndResyncsAndRestarts) {
        bench b;
        for (int i = 0; i < 6; ++i) {
            ASSERT_EQ(b.push(), 16u);
        }
        ASSERT_EQ(b.pull(), 24u); // started
        std::size_t made = 24;
        while (made == 24) { // no more pushes: it runs dry
            made = b.pull();
        }
        EXPECT_LT(made, 24u);
        EXPECT_EQ(b.j.report(*b.st).underruns, 1u);
        EXPECT_EQ(b.j.report(*b.st).phase, async_phase::filling);
        EXPECT_EQ(b.pull(), 0u); // filling again
        EXPECT_EQ(b.j.report(*b.st).underruns, 1u);
        // The ring holds 256: pushes past it keep what fits.
        std::size_t kept = 0;
        for (int i = 0; i < 20; ++i) {
            kept += b.push();
        }
        EXPECT_EQ(kept, 256u - (b.st->head - kept - b.st->tail));
        EXPECT_GE(b.j.report(*b.st).overruns, 1u);
        // A backlog of 256 is above the high water of 3 x 48 = 144: the start discards to the target
        // and a window, so fill past the high water once running.
        ASSERT_EQ(b.pull(), 24u);
        for (int i = 0; i < 12; ++i) {
            static_cast<void>(b.push());
        }
        ASSERT_EQ(b.pull(), 24u);
        EXPECT_EQ(b.j.report(*b.st).resyncs, 1u);
        EXPECT_LE(sim::backlog<bench::link>(*b.st), 48.0);
        // restart: empty, filling, the estimate forgotten.
        b.st->servo.integral = 1e-4f;
        b.j.restart(*b.st);
        EXPECT_EQ(b.st->head, b.st->tail);
        EXPECT_EQ(b.j.report(*b.st).phase, async_phase::filling);
        EXPECT_FLOAT_EQ(b.st->servo.integral, 0.0f);
        // reset: all zero but the ring's frames.
        b.j.reset(*b.st);
        bench::link::state zero{};
        zero.ring = b.st->ring;
        EXPECT_EQ(std::memcmp(b.st.get(), &zero, sizeof zero), 0);
    }

    // Every format locks as float does at 32-frame pushes and pulls, the fixed formats at half
    // of full scale.
    // @relation(CAT-ASYNC-001, scope=function)
    TEST(async, EveryFormatLocks) {
        for (const double ppm : {200.0, -200.0}) {
            EXPECT_TRUE(sim::locks(sim::direct(sized<32, 32, double>{}, 32, {32}, ppm, k_seconds, whole_beats(32, ppm)),
                                   ppm, 5.0, k_within, 32.0 + 8.0))
                << "double, " << ppm;
            EXPECT_TRUE(
                sim::locks(sim::direct(sized<32, 32, catenae::q15>{}, 32, {32}, ppm, k_seconds, whole_beats(32, ppm)),
                           ppm, 5.0, k_within, 32.0 + 8.0))
                << "q15, " << ppm;
            EXPECT_TRUE(sim::locks(
                sim::direct(sized<32, 32, catenae::q31, 2>{}, 32, {32}, ppm, k_seconds, whole_beats(32, ppm)), ppm, 5.0,
                k_within, 32.0 + 8.0))
                << "q31, " << ppm;
            EXPECT_TRUE(
                sim::locks(sim::direct(sized<32, 32, catenae::q4_27>{}, 32, {32}, ppm, k_seconds, whole_beats(32, ppm)),
                           ppm, 5.0, k_within, 32.0 + 8.0))
                << "q4_27, " << ppm;
        }
    }

} // namespace
