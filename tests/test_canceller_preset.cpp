/// @file test_canceller_preset.cpp
/// @brief The feedback preset and the prewhitening's design: `from_spec()` of `feedback(rate, hop)` is
/// MuTap's `pem_afc_preset` at every geometry it certifies, the lags and the window scale with the
/// rate, and what the prewhitening's designer refuses.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_afc_preset.cpp at c6ce7a7 (NOTICE.md), its canceller's part: MuTap's preset
// sets the core at its defaults per hop at every geometry, the predictor's lags at the 48 kHz
// pitch range in hertz (120 to 1,500 Hz) and its window at the 48 kHz window in seconds, 1024
// frames' worth, whole hops and two at least. Its shadow's two numbers are the howl guard's, not
// the canceller's. The identification across rates, the preset's other claim, is
// test_canceller_echo.cpp's.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/battery.h"
#include "cancellers/loop_battery.h"
#include "catenae/canceller.h"
#include "catenae/canceller_design.h"
#include "catenae/check.h"
#include "catenae/howl_detector.h"
#include "catenae/howl_guard.h"
#include "catenae_test/check_trap.h"

namespace {

    namespace cn = catenae_test::cancellers;
    using catenae::status;

    template <typename T>
    class canceller_preset_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(canceller_preset_formats,
                     formats, ); // the empty name generator: Clang asks for the third argument

    /// Whether two values have the same bits.
    template <typename T>
    bool same_bits(T a, T b) {
        return std::memcmp(&a, &b, sizeof a) == 0;
    }


    template <typename S>
    bool same_numbers(const catenae::canceller_numbers<S>& a, const catenae::canceller_numbers<S>& b) {
        return same_bits(a.transition, b.transition) && same_bits(a.noise_smoothing, b.noise_smoothing)
               && same_bits(a.initial_uncertainty, b.initial_uncertainty)
               && same_bits(a.uncertainty_decay, b.uncertainty_decay) && same_bits(a.regularization, b.regularization)
               && same_bits(a.transient_floor, b.transient_floor) && same_bits(a.novelty_smoothing, b.novelty_smoothing)
               && same_bits(a.novelty_floor, b.novelty_floor) && same_bits(a.narrowband_guard, b.narrowband_guard)
               && a.narrowband_hold == b.narrowband_hold && a.adapt == b.adapt && a.constrained == b.constrained
               && same_bits(a.converge_ratio, b.converge_ratio) && a.converge_hold == b.converge_hold
               && same_bits(a.activity_ratio, b.activity_ratio) && same_bits(a.rescue_drop_ratio, b.rescue_drop_ratio)
               && a.rescue_hold == b.rescue_hold && a.rescue_cooldown == b.rescue_cooldown
               && same_bits(a.shadow_transition, b.shadow_transition) && same_bits(a.shadow_ratio, b.shadow_ratio)
               && a.shadow_hold == b.shadow_hold;
    }


    template <typename S>
    bool same_numbers(const catenae::canceller_numbers<S, catenae::nlms>& a,
                      const catenae::canceller_numbers<S, catenae::nlms>& b) {
        return a.adapt == b.adapt && a.constrained == b.constrained && same_bits(a.step_size, b.step_size)
               && same_bits(a.regularization, b.regularization) && same_bits(a.power_smoothing, b.power_smoothing)
               && same_bits(a.relative_regularization, b.relative_regularization)
               && same_bits(a.ipc_smoothing, b.ipc_smoothing) && a.ipc_step_scaling == b.ipc_step_scaling
               && same_bits(a.ipc_freeze_threshold, b.ipc_freeze_threshold)
               && same_bits(a.transient_freeze_ratio, b.transient_freeze_ratio);
    }


    template <typename S>
    bool same_numbers(const catenae::prewhitening_numbers<S>& a, const catenae::prewhitening_numbers<S>& b) {
        return a.order == b.order && same_bits(a.ridge, b.ridge) && a.window == b.window
               && a.shortest_lag == b.shortest_lag && a.longest_lag == b.longest_lag
               && same_bits(a.largest_gain, b.largest_gain) && same_bits(a.voicing, b.voicing)
               && same_bits(a.warping, b.warping);
    }


    /// MuTap's core defaults, by core.
    template <typename S, typename Core>
    catenae::canceller_numbers<S, Core> core_defaults() {
        if constexpr (std::is_same<Core, catenae::kalman>::value) {
            return cn::kalman_defaults<S>();
        }
        else {
            return cn::nlms_defaults<S>();
        }
    }


    /// MuTap's predictor at its defaults at 48 kHz, by policy kind.
    template <typename S, typename Prewhitening>
    catenae::prewhitening_numbers<S> predictor_defaults() {
        if constexpr (std::is_same<Prewhitening, cn::warped_whitening<S>>::value) {
            return cn::warped_numbers<S>();
        }
        else {
            return cn::speech_numbers<S>();
        }
    }


    /// The icount harness's corpus MuTap's preset test runs: xorshift noise through three taps at
    /// half a hop, a hop and a hop and a half, in frames, so the same signal at every rate.
    struct corpus {
        std::vector<double> x;
        std::vector<double> y;
        std::size_t         hop;
        std::size_t         hops;

        corpus(std::size_t hop_size, std::size_t n_hops)
        : hop(hop_size)
        , hops(n_hops) {
            const std::size_t n = hops * hop;
            x.resize(n);
            y.resize(n);
            std::uint32_t s    = 0x9E3779B9U;
            const auto    next = [&s]() noexcept {
                s ^= s << 13;
                s ^= s >> 17;
                s ^= s << 5;
                return (static_cast<double>(s) / 2147483648.0 - 1.0) * 0.1;
            };
            for (double& v : x) {
                v = next();
            }
            const std::size_t d1 = hop / 2;
            const std::size_t d2 = hop;
            const std::size_t d3 = 3 * hop / 2;
            for (std::size_t i = 0; i < n; ++i) {
                y[i] = 0.25 * x[(i + n - d1) % n] - 0.12 * x[(i + n - d2) % n] + 0.06 * x[(i + n - d3) % n]
                       + 0.001 * next();
            }
        }

        const double* xb(std::size_t i) const {
            return &x[(i % hops) * hop];
        }

        const double* yb(std::size_t i) const {
            return &y[(i % hops) * hop];
        }
    };


    /// A speech cascade with room for 96 kHz: lags to 800 frames and a window to 2048.
    template <typename S>
    using wide_speech = catenae::speech_prewhitening<S, 16, 800, 2048>;

    template <typename S, std::size_t Hop, typename Core = catenae::kalman>
    using wide_design = catenae::canceller_design<S, 1, 1, Hop, Core, wide_speech<S>>;

    template <typename S, typename Core = catenae::kalman>
    using wide_spec = catenae::canceller_spec<S, 1, 1, Core, wide_speech<S>>;

#if !CATENAE_TEST_CANCELLER_CLAIMS // the design's tests: the canceller's image alone

    /// Claim 123 for one stage: from_spec() of the feedback preset at 48 kHz is MuTap's preset field for
    /// field, and a stage made from it runs 128 hops bit for bit as one made from MuTap's numbers.
    template <typename S, typename Core, typename Prewhitening, std::size_t Hop, std::size_t Partitions>
    void preset_reproduces() {
        using stage_t  = catenae::canceller<S, 1, 1, Hop, Partitions, Core, Prewhitening>;
        using design_t = typename stage_t::design_type;
        const auto made =
            design_t::from_spec(catenae::canceller_spec<S, 1, 1, Core, Prewhitening>::feedback(S(48000), Hop));
        ASSERT_TRUE(made.has_value()) << Hop << " by " << Partitions;
        const auto numbers   = core_defaults<S, Core>();
        const auto predictor = predictor_defaults<S, Prewhitening>();
        EXPECT_TRUE(same_numbers(made->numbers(), numbers)) << Hop << " by " << Partitions;
        EXPECT_TRUE(same_numbers(made->prewhitening(), predictor)) << Hop << " by " << Partitions;
        cn::canceller_dut<stage_t> a{stage_t{*made}};
        cn::canceller_dut<stage_t> b{stage_t{design_t::from_table(numbers, predictor)}};
        const corpus               c(Hop, 64);
        std::vector<double>        ea(Hop);
        std::vector<double>        eb(Hop);
        for (std::size_t i = 0; i < 128; ++i) {
            a.process_block(c.xb(i), c.yb(i), ea.data());
            b.process_block(c.xb(i), c.yb(i), eb.data());
            for (std::size_t k = 0; k < Hop; ++k) {
                ASSERT_TRUE(same_bits(ea[k], eb[k])) << "hop " << i << ", frame " << k;
            }
        }
    }


    // MuTap's preset at 48 kHz, at the external's geometry (hop 256, 8 partitions) and the
    // claims' (hop 64, 16), for each core behind each predictor, as MuTap's test runs them.
    // @relation(CAT-CANCELLER-DESIGN-010, scope=function)
    TYPED_TEST(canceller_preset_formats, FeedbackIsMutapsPresetAt48kHz) {
        using sample = TypeParam;
        preset_reproduces<sample, catenae::kalman, cn::speech_whitening<sample>, 256, 8>();
        preset_reproduces<sample, catenae::kalman, cn::speech_whitening<sample>, 64, 16>();
        preset_reproduces<sample, catenae::kalman, cn::warped_whitening<sample>, 256, 8>();
        preset_reproduces<sample, catenae::kalman, cn::warped_whitening<sample>, 64, 16>();
        preset_reproduces<sample, catenae::nlms, cn::speech_whitening<sample>, 256, 8>();
        preset_reproduces<sample, catenae::nlms, cn::warped_whitening<sample>, 64, 16>();
    }

    // The lags are the pitch range in hertz and the window the 48 kHz window in seconds, whole
    // hops and two at least, and the core stays at its defaults at every rate. MuTap's numbers:
    // 32 to 400 frames and 1024 at 48 kHz, 29 to 368 and 1024 at 44.1 kHz (941 frames rounded up to
    // the hop), 64 to 800 and 2048 at 96 kHz; 2048 at hop 64 and 96 kHz and at hop 1024 and
    // 44.1 kHz, two hops.
    // @relation(CAT-CANCELLER-DESIGN-011, scope=function)
    TYPED_TEST(canceller_preset_formats, ScalesTheLagsAndTheWindowWithTheRate) {
        using sample    = TypeParam;
        const auto at48 = wide_design<sample, 256>::from_spec(wide_spec<sample>::feedback(sample(48000), 256));
        const auto at44 = wide_design<sample, 256>::from_spec(wide_spec<sample>::feedback(sample(44100), 256));
        const auto at96 = wide_design<sample, 256>::from_spec(wide_spec<sample>::feedback(sample(96000), 256));
        ASSERT_TRUE(at48.has_value() && at44.has_value() && at96.has_value());
        EXPECT_EQ(at48->prewhitening().shortest_lag, 32u);
        EXPECT_EQ(at48->prewhitening().longest_lag, 400u);
        EXPECT_EQ(at48->prewhitening().window, 1024u);
        EXPECT_EQ(at44->prewhitening().shortest_lag, 29u);
        EXPECT_EQ(at44->prewhitening().longest_lag, 368u);
        EXPECT_EQ(at44->prewhitening().window, 1024u);
        EXPECT_EQ(at96->prewhitening().shortest_lag, 64u);
        EXPECT_EQ(at96->prewhitening().longest_lag, 800u);
        EXPECT_EQ(at96->prewhitening().window, 2048u);
        for (const auto* d : {&at48, &at44, &at96}) {
            EXPECT_TRUE(same_numbers((*d)->numbers(), cn::kalman_defaults<sample>()));
        }
        const auto hop64 = wide_design<sample, 64>::from_spec(wide_spec<sample>::feedback(sample(96000), 64));
        ASSERT_TRUE(hop64.has_value());
        EXPECT_EQ(hop64->prewhitening().window, 2048u);
        const auto hop1024 = wide_design<sample, 1024>::from_spec(wide_spec<sample>::feedback(sample(44100), 1024));
        ASSERT_TRUE(hop1024.has_value());
        EXPECT_EQ(hop1024->prewhitening().window, 2048u);
        const auto nlms = wide_design<sample, 256, catenae::nlms>::from_spec(
            wide_spec<sample, catenae::nlms>::feedback(sample(44100), 256));
        ASSERT_TRUE(nlms.has_value());
        EXPECT_TRUE(same_numbers(nlms->numbers(), cn::nlms_defaults<sample>()));
    }

    // Each policy's defaults are MuTap's predictors' at 48 kHz: order 16, a ridge of 1e-4 and a
    // window of 1024 frames' worth; the speech cascade's pitch from 120 to 1,500 Hz, its gain within
    // 0.9 and its voicing 0.3; the warped predictor's warping 0.5. A policy of a lower largest order
    // defaults to it.
    // @relation(CAT-CANCELLER-DESIGN-012, scope=function)
    TYPED_TEST(canceller_preset_formats, PrewhiteningDefaultsAreMutaps) {
        using sample       = TypeParam;
        constexpr auto lpc = catenae::prewhitening_spec<catenae::lpc_prewhitening<sample, 16, 1024>>::defaults();
        constexpr auto sp  = catenae::prewhitening_spec<cn::speech_whitening<sample>>::defaults();
        constexpr auto wp  = catenae::prewhitening_spec<cn::warped_whitening<sample>>::defaults();
        constexpr auto low = catenae::prewhitening_spec<catenae::lpc_prewhitening<sample, 8, 1024>>::defaults();
        const sample   wnd = sample(1024) / sample(48000);
        EXPECT_EQ(lpc.order, 16u);
        EXPECT_EQ(lpc.ridge, sample(1e-4));
        EXPECT_EQ(lpc.window, wnd);
        EXPECT_EQ(sp.order, 16u);
        EXPECT_EQ(sp.window, wnd);
        EXPECT_EQ(sp.lowest_pitch, sample(120));
        EXPECT_EQ(sp.highest_pitch, sample(1500));
        EXPECT_EQ(sp.largest_gain, sample(0.9));
        EXPECT_EQ(sp.voicing, sample(0.3));
        EXPECT_EQ(wp.order, 16u);
        EXPECT_EQ(wp.window, wnd);
        EXPECT_EQ(wp.warping, sample(0.5));
        EXPECT_EQ(low.order, 8u);
    }

    /// Whether the speech spec `s` is refused at hop 64 with `why`.
    template <typename S>
    bool speech_refused(const catenae::canceller_spec<S, 1, 1, catenae::kalman, cn::speech_whitening<S>>& s,
                        status                                                                            why) {
        const auto d = catenae::canceller_design<S, 1, 1, 64, catenae::kalman, cn::speech_whitening<S>>::from_spec(s);
        return !d.has_value() && d.error() == why;
    }


    // What from_spec() refuses of a prewhitening: a non-finite member or a pitch of no hertz as
    // invalid; an order outside 1 to the policy's, a ridge of 0, a window past the policy's or
    // under twice the longest lag, a longest lag past the policy's, the shortest not under it, a gain
    // outside (0, 1) and a warping outside (-1, 1) as out of range; a rescue with prewhitening as
    // unsupported, which MuTap never ran.
    // @relation(CAT-CANCELLER-DESIGN-013, scope=function)
    TYPED_TEST(canceller_preset_formats, WhatThePrewhiteningsDesignerRefuses) {
        using sample     = TypeParam;
        using spec_t     = catenae::canceller_spec<sample, 1, 1, catenae::kalman, cn::speech_whitening<sample>>;
        const spec_t at  = spec_t::feedback(sample(48000), 64);
        const auto   pw  = at.prewhitening;
        const sample nan = std::numeric_limits<sample>::quiet_NaN();
        EXPECT_FALSE(speech_refused(at, status::out_of_range));
        EXPECT_TRUE(speech_refused(at.with_prewhitening(pw.with_ridge(nan)), status::invalid_argument));
        EXPECT_TRUE(speech_refused(at.with_prewhitening(pw.with_lowest_pitch(sample(0))), status::invalid_argument));
        EXPECT_TRUE(speech_refused(at.with_prewhitening(pw.with_order(0)), status::out_of_range));
        EXPECT_TRUE(speech_refused(at.with_prewhitening(pw.with_order(17)), status::out_of_range));
        EXPECT_TRUE(speech_refused(at.with_prewhitening(pw.with_ridge(sample(0))), status::out_of_range));
        EXPECT_TRUE(
            speech_refused(at.with_prewhitening(pw.with_window(sample(2048) / sample(48000))), status::out_of_range));
        EXPECT_TRUE(
            speech_refused(at.with_prewhitening(pw.with_window(sample(512) / sample(48000))), status::out_of_range))
            << "512 frames hold one 400-frame lag, not two";
        EXPECT_TRUE(speech_refused(at.with_prewhitening(pw.with_lowest_pitch(sample(100))), status::out_of_range))
            << "480 frames is past the policy's 400";
        EXPECT_TRUE(speech_refused(at.with_prewhitening(pw.with_highest_pitch(sample(120))), status::out_of_range));
        EXPECT_TRUE(speech_refused(at.with_prewhitening(pw.with_largest_gain(sample(1))), status::out_of_range));
        EXPECT_TRUE(speech_refused(at.with_rescue_drop_ratio(sample(0.5)), status::unsupported));
        using warped_spec   = catenae::canceller_spec<sample, 1, 1, catenae::nlms, cn::warped_whitening<sample>>;
        using warped        = catenae::canceller_design<sample, 1, 1, 64, catenae::nlms, cn::warped_whitening<sample>>;
        const warped_spec w = warped_spec::feedback(sample(48000), 64);
        EXPECT_TRUE(warped::from_spec(w).has_value());
        EXPECT_EQ(warped::from_spec(w.with_prewhitening(w.prewhitening.with_warping(sample(1)))).error(),
                  status::out_of_range);
        // A rate of 0 set on the preset, not given to it: the preset's calibration hop is the stage's hop over the
        // rate, which MSVC, seeing a constant 0, refuses as a division by zero.
        EXPECT_EQ(warped::from_spec(w.with_sample_rate(sample(0))).error(), status::invalid_argument);
    }

    // A prewhitened table is checked as from_spec()'s result is: a field its kind does not read is 0,
    // and the window, the lags and a rescue as from_spec() holds them.
    // @relation(CAT-CANCELLER-DESIGN-013, scope=function)
    TYPED_TEST(canceller_preset_formats, APrewhitenedTableIsCheckedAsMakesResultIs) {
        using sample = TypeParam;
        using design = catenae::canceller_design<sample, 1, 1, 64, catenae::kalman, cn::speech_whitening<sample>>;
        constexpr auto numbers = catenae::canceller_numbers<sample>{
            sample(0.9995), sample(0.9), sample(1), sample(1), sample(1e-12), sample(0),   sample(0),
            sample(0),      sample(0),   0u,        true,      true,          sample(0.9), 20u,
            sample(16),     sample(0),   24u,       375u,      sample(0.999), sample(2),   56u};
        constexpr auto   speech   = catenae::prewhitening_numbers<sample>{16u,  sample(1e-4), 1024u,       32u,
                                                                          400u, sample(0.9),  sample(0.3), sample(0)};
        constexpr design constant = design::from_table(numbers, speech);
        static_assert(constant.prewhitening().longest_lag == 400u, "a table that is a design's makes a constant");
        const auto rejects = [&](const catenae::canceller_numbers<sample>&    n,
                                 const catenae::prewhitening_numbers<sample>& p) {
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design::from_table(n, p)));
        };
        auto p    = speech;
        p.warping = sample(0.5);
        rejects(numbers, p);
        p        = speech;
        p.window = 1000u;
        rejects(numbers, p);
        p             = speech;
        p.longest_lag = 600u;
        rejects(numbers, p);
        p        = speech;
        p.window = 640u;
        rejects(numbers, p);
        auto n              = numbers;
        n.rescue_drop_ratio = sample(0.5);
        rejects(n, speech);
    }


    /// The library's guard of one microphone over its detector at hops of `Hop`.
    template <typename S, std::size_t Hop>
    using guard_at = catenae::howl_guard<S, 1, catenae::howl_detector<S, 1, 32, Hop>>;

    /// MuTap's guard preset at `rate` and hops of `Hop` makes a guard, and a guarded Kalman core's
    /// feedback preset a design: MuTap's "every one of these constructs a guard".
    template <typename S, std::size_t Hop>
    void guard_preset_makes(double rate) {
        using guard_t     = guard_at<S, Hop>;
        using design_t    = catenae::canceller_design<S, 1, 1, Hop, catenae::kalman, catenae::no_prewhitening, guard_t>;
        using spec_t      = catenae::canceller_spec<S, 1, 1, catenae::kalman, catenae::no_prewhitening, guard_t>;
        const S    fs     = static_cast<S>(rate);
        const auto spec   = guard_t::spec_type::feedback(fs, Hop);
        const auto guard  = guard_t::from_spec(spec, fs, Hop);
        const auto design = design_t::from_spec(spec_t::feedback(fs, Hop));
        EXPECT_TRUE(guard.has_value()) << rate << " / " << Hop;
        EXPECT_TRUE(design.has_value()) << rate << " / " << Hop;
        EXPECT_EQ(spec_t::feedback(fs, Hop).guard.detector.f_hi_hz, spec.detector.f_hi_hz);
        EXPECT_EQ(spec_t::feedback(fs, Hop).guard.detector.growth_window, spec.detector.growth_window);
        // The defaults alone are refused where the geometry forces a field, which is what the preset is for.
        const bool forced = spec.detector.f_hi_hz < catenae::howl_detector_spec<S>::defaults().f_hi_hz
                            || spec.detector.growth_window > catenae::howl_detector_spec<S>::defaults().growth_window;
        EXPECT_EQ(guard_t::from_spec(guard_t::spec_type::defaults(), fs, Hop).has_value(), !forced)
            << rate << " / " << Hop;
    }

    // MuTap's GuardPresetForcesTheDetectorsGeometry without its comparison with MuTap-Max: at 48 kHz and
    // hops of 64 the detector's defaults untouched, the loop's 10 ms and the ceiling's -6 dB MuTap's
    // preset's own; at 16 kHz the top band under 0.45 of the rate, 7,200 Hz; at hops of 1024 and
    // 44.1 kHz the fit 3 hops, 69.7 ms; every geometry MuTap's test runs makes a guard and a guarded
    // canceller's design; a rate or a hop that is not above 0 is refused. The loop period and the ceiling
    // are calibrations MuTap's preset takes as arguments: the loop writes the first, in frames
    // (`with_loop_period()`), and a caller the second by `with_detector()`.
    // @relation(CAT-HOWL-GUARD-017, CAT-HOWL-DETECTOR-012, scope=function)
    TYPED_TEST(canceller_preset_formats, GuardPresetForcesTheDetectorsGeometry) {
        using sample        = TypeParam;
        using spec_t        = typename guard_at<sample, 64>::spec_type;
        const auto defaults = catenae::howl_detector_spec<sample>::defaults();
        const auto g48      = spec_t::feedback(sample(48000), 64);
        EXPECT_EQ(g48.detector.f_hi_hz, sample(16000));
        EXPECT_EQ(g48.detector.growth_window, sample(0.0213));
        EXPECT_EQ(g48.detector.loop_period, sample(0.010));
        EXPECT_EQ(g48.detector.ceiling_db, sample(-6));
        EXPECT_EQ(g48.detector.f_lo_hz, defaults.f_lo_hz);
        EXPECT_EQ(g48.detector.q, defaults.q);
        EXPECT_EQ(g48.shadow_time, spec_t::defaults().shadow_time);
        EXPECT_EQ(g48.policy.d_db, spec_t::defaults().policy.d_db);
        // 16 kHz: the top band under 0.45 fs, 7,200 Hz (MuTap's, in double; in float 0.45 of the rate
        // in float, as the spec's type computes it).
        const sample top16 = spec_t::feedback(sample(16000), 64).detector.f_hi_hz;
        EXPECT_EQ(top16, sample(0.45) * sample(16000));
        EXPECT_NEAR(static_cast<double>(top16), 7200.0, 1e-3);
        // Hops of 1024 at 44.1 kHz: the growth fit spans 3 hops (69.7 ms), by MuTap's margin.
        const sample fit = spec_t::feedback(sample(44100), 1024).detector.growth_window;
        std::printf("[ guard preset ] %s: the top band at 16 kHz %.9g Hz, the fit at hops of 1024 and 44.1 kHz "
                    "%.9g s\n",
                    std::is_same<sample, float>::value ? "float" : "double", static_cast<double>(top16),
                    static_cast<double>(fit));
        EXPECT_GT(static_cast<double>(fit), 3.0 * 1024.0 / 44100.0);
        EXPECT_LT(static_cast<double>(fit), 3.0 * 1024.0 / 44100.0 * 1.001);
        if (std::is_same<sample, double>::value) {
            EXPECT_EQ(static_cast<double>(fit), 3.0 * (1.0 + 1e-9) * 1024.0 / 44100.0) << "MuTap's, to the bit";
        }
        for (const double fs : {16000.0, 44100.0, 48000.0, 96000.0}) {
            guard_preset_makes<sample, 64>(fs);
            guard_preset_makes<sample, 256>(fs);
            guard_preset_makes<sample, 1024>(fs);
        }
        using guard_t = guard_at<sample, 64>;
        EXPECT_EQ(guard_t::from_spec(spec_t::feedback(sample(48000), 0), sample(48000), 0).error(),
                  status::invalid_argument);
        EXPECT_EQ(guard_t::from_spec(spec_t::feedback(sample(-1), 64), sample(-1), 64).error(),
                  status::invalid_argument);
    }

#endif

#if CATENAE_TEST_CANCELLER_CLAIMS || CATENAE_TEST_CANCELLER_LONG // the claim, or the canary: a long check

    /// The Kalman core behind a speech cascade with room for 96 kHz, at hop 256 and 8 partitions.
    using rate_stage = catenae::canceller<double, 1, 1, 256, 8, catenae::kalman, wide_speech<double>>;

    /// The path's misalignment after 400 hops of the corpus through the preset at `rate`.
    double identified_at(double rate) {
        const auto design = rate_stage::design_type::from_spec(wide_spec<double>::feedback(rate, 256));
        EXPECT_TRUE(design.has_value()) << rate;
        cn::canceller_dut<rate_stage> dut{rate_stage{*design}};
        const corpus                  c(256, 64);
        std::vector<double>           e(256);
        for (std::size_t i = 0; i < 400; ++i) {
            dut.process_block(c.xb(i), c.yb(i), e.data());
        }
        std::vector<double> h(2048, 0.0);
        h[128] = 0.25;
        h[256] = -0.12;
        h[384] = 0.06;
        return cn::misalignment_db(h, dut.path());
    }


#if CATENAE_TEST_CANCELLER_CLAIMS

    // The canceller's open-loop identification does not depend on the rate once the preset scales
    // it: the corpus is in frames and the path in hops, so only the preset's numbers move with
    // the rate. At 44.1 and 48 kHz the window is 1024 frames either way and the pitch tap stays off
    // on white noise, so the two are the same; at 96 kHz the window is 2048 and the fit sees twice
    // the data. MuTap measured -27.21, -27.21 and -30.99 dB, a spread of 3.78, on macOS.
    void open_loop_identification_matches_across_rates() {
        std::vector<double> reached;
        for (const double rate : {44100.0, 48000.0, 96000.0}) {
            reached.push_back(identified_at(rate));
            EXPECT_LT(reached.back(), -24.0) << rate;
        }
        cn::print_values("the preset's identification at 44.1, 48 and 96 kHz, misalignment dB", reached);
        const auto [lo, hi] = std::minmax_element(reached.begin(), reached.end());
        EXPECT_LT(*hi - *lo, 6.0);
    }

#else // the canary

    // The canary: 48 kHz alone, at the claim's floor.
    void open_loop_identification_matches_across_rates() {
        const double reached = identified_at(48000.0);
        std::printf("[ canceller preset ] identification at 48 kHz: misalignment %+.2f dB\n", reached);
        EXPECT_LT(reached, -24.0);
    }

#endif

    // The claim in the claims images, its canary in the canceller's image: each above, as
    // `open_loop_identification_matches_across_rates`.
    // @relation(CAT-CANCELLER-DESIGN-014, scope=function)
    TEST(canceller_preset, OpenLoopIdentificationMatchesAcrossRates) {
        open_loop_identification_matches_across_rates();
    }

#endif

} // namespace
