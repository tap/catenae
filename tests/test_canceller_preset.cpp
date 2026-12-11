/// @file test_canceller_preset.cpp
/// @brief The feedback preset and the prewhitening's design: `make()` of `feedback(rate, block)` is
/// MuTap's `pem_afc_preset` at every geometry it certifies, the lags and the window scale with the
/// rate, and what the prewhitening's designer refuses.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_afc_preset.cpp at c6ce7a7 (NOTICE.md), its canceller's part: MuTap's preset
// sets the core at its defaults per block at every geometry, the predictor's lags at the 48 kHz
// pitch range in hertz (120 to 1,500 Hz) and its window at the 48 kHz window in seconds, 1024
// frames' worth, whole blocks and two at least. Its shadow's two numbers are the howl guard's, not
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
    /// half a block, a block and a block and a half, in frames, so the same signal at every rate.
    struct corpus {
        std::vector<double> x;
        std::vector<double> y;
        std::size_t         block;
        std::size_t         blocks;

        corpus(std::size_t block_size, std::size_t n_blocks)
        : block(block_size)
        , blocks(n_blocks) {
            const std::size_t n = blocks * block;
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
            const std::size_t d1 = block / 2;
            const std::size_t d2 = block;
            const std::size_t d3 = 3 * block / 2;
            for (std::size_t i = 0; i < n; ++i) {
                y[i] = 0.25 * x[(i + n - d1) % n] - 0.12 * x[(i + n - d2) % n] + 0.06 * x[(i + n - d3) % n]
                       + 0.001 * next();
            }
        }

        const double* xb(std::size_t i) const {
            return &x[(i % blocks) * block];
        }

        const double* yb(std::size_t i) const {
            return &y[(i % blocks) * block];
        }
    };


    /// A speech cascade with room for 96 kHz: lags to 800 frames and a window to 2048.
    template <typename S>
    using wide_speech = catenae::speech_prewhitening<S, 16, 800, 2048>;

    template <typename S, std::size_t Block, typename Core = catenae::kalman>
    using wide_design = catenae::canceller_design<S, 1, 1, Block, Core, wide_speech<S>>;

    template <typename S, typename Core = catenae::kalman>
    using wide_spec = catenae::canceller_spec<S, 1, 1, Core, wide_speech<S>>;

#if !CATENAE_TEST_CANCELLER_CLAIMS // the design's tests: the canceller's image alone

    /// Claim 123 for one stage: make() of the feedback preset at 48 kHz is MuTap's preset field for
    /// field, and a stage made from it runs 128 blocks bit for bit as one made from MuTap's numbers.
    template <typename S, typename Core, typename Prewhitening, std::size_t Block, std::size_t Partitions>
    void preset_reproduces() {
        using stage_t  = catenae::canceller<S, 1, 1, Block, Partitions, Core, Prewhitening>;
        using design_t = typename stage_t::design_type;
        const auto made =
            design_t::make(catenae::canceller_spec<S, 1, 1, Core, Prewhitening>::feedback(S(48000), Block));
        ASSERT_TRUE(made.has_value()) << Block << " by " << Partitions;
        const auto numbers   = core_defaults<S, Core>();
        const auto predictor = predictor_defaults<S, Prewhitening>();
        EXPECT_TRUE(same_numbers(made->numbers(), numbers)) << Block << " by " << Partitions;
        EXPECT_TRUE(same_numbers(made->prewhitening(), predictor)) << Block << " by " << Partitions;
        cn::canceller_dut<stage_t> a{stage_t{*made}};
        cn::canceller_dut<stage_t> b{stage_t{design_t::from_table(numbers, predictor)}};
        const corpus               c(Block, 64);
        std::vector<double>        ea(Block);
        std::vector<double>        eb(Block);
        for (std::size_t i = 0; i < 128; ++i) {
            a.process_block(c.xb(i), c.yb(i), ea.data());
            b.process_block(c.xb(i), c.yb(i), eb.data());
            for (std::size_t k = 0; k < Block; ++k) {
                ASSERT_TRUE(same_bits(ea[k], eb[k])) << "block " << i << ", frame " << k;
            }
        }
    }


    // MuTap's preset at 48 kHz, at the external's geometry (block 256, 8 partitions) and the
    // claims' (block 64, 16), for each core behind each predictor, as MuTap's test runs them.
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
    // blocks and two at least, and the core stays at its defaults at every rate. MuTap's numbers:
    // 32 to 400 frames and 1024 at 48 kHz, 29 to 368 and 1024 at 44.1 kHz (941 frames rounded up to
    // the block), 64 to 800 and 2048 at 96 kHz; 2048 at block 64 and 96 kHz and at block 1024 and
    // 44.1 kHz, two blocks.
    // @relation(CAT-CANCELLER-DESIGN-011, scope=function)
    TYPED_TEST(canceller_preset_formats, ScalesTheLagsAndTheWindowWithTheRate) {
        using sample    = TypeParam;
        const auto at48 = wide_design<sample, 256>::make(wide_spec<sample>::feedback(sample(48000), 256));
        const auto at44 = wide_design<sample, 256>::make(wide_spec<sample>::feedback(sample(44100), 256));
        const auto at96 = wide_design<sample, 256>::make(wide_spec<sample>::feedback(sample(96000), 256));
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
        const auto block64 = wide_design<sample, 64>::make(wide_spec<sample>::feedback(sample(96000), 64));
        ASSERT_TRUE(block64.has_value());
        EXPECT_EQ(block64->prewhitening().window, 2048u);
        const auto block1024 = wide_design<sample, 1024>::make(wide_spec<sample>::feedback(sample(44100), 1024));
        ASSERT_TRUE(block1024.has_value());
        EXPECT_EQ(block1024->prewhitening().window, 2048u);
        const auto nlms = wide_design<sample, 256, catenae::nlms>::make(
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

    /// Whether the speech spec `s` is refused at block 64 with `why`.
    template <typename S>
    bool speech_refused(const catenae::canceller_spec<S, 1, 1, catenae::kalman, cn::speech_whitening<S>>& s,
                        status                                                                            why) {
        const auto d = catenae::canceller_design<S, 1, 1, 64, catenae::kalman, cn::speech_whitening<S>>::make(s);
        return !d.has_value() && d.error() == why;
    }


    // What make() refuses of a prewhitening: a non-finite member or a pitch of no hertz as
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
        EXPECT_TRUE(warped::make(w).has_value());
        EXPECT_EQ(warped::make(w.with_prewhitening(w.prewhitening.with_warping(sample(1)))).error(),
                  status::out_of_range);
        // A rate of 0 set on the preset, not given to it: the preset's hop is the block over the rate,
        // which MSVC, seeing a constant 0, refuses as a division by zero.
        EXPECT_EQ(warped::make(w.with_sample_rate(sample(0))).error(), status::invalid_argument);
    }

    // A prewhitened table is checked as make()'s result is: a field its kind does not read is 0,
    // and the window, the lags and a rescue as make() holds them.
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

#endif

#if CATENAE_TEST_CANCELLER_CLAIMS || CATENAE_TEST_CANCELLER_LONG // the claim, or the canary: a long check

    /// The Kalman core behind a speech cascade with room for 96 kHz, at block 256 and 8 partitions.
    using rate_stage = catenae::canceller<double, 1, 1, 256, 8, catenae::kalman, wide_speech<double>>;

    /// The path's misalignment after 400 blocks of the corpus through the preset at `rate`.
    double identified_at(double rate) {
        const auto design = rate_stage::design_type::make(wide_spec<double>::feedback(rate, 256));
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
    // it: the corpus is in frames and the path in blocks, so only the preset's numbers move with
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
