/// @file test_canceller_design.cpp
/// @brief The canceller's design (include/catenae/canceller_design.h): the echo preset, its
/// rescaling against MuTap's, what is refused, and a table.
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>

#include <gtest/gtest.h>

#include "catenae/canceller_design.h"
#include "catenae/check.h"
#include "catenae_test/check_trap.h"

namespace {

    template <typename T>
    class canceller_design_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(canceller_design_formats,
                     formats, ); // the empty name generator: Clang asks for the third argument

    using catenae::status;

    template <typename S>
    using spec = catenae::canceller_spec<S, 1, 1>;

    /// `x`, as the compiler cannot know it: the C library's `pow`, which the designer calls, is
    /// then called here too, where a constant argument would be folded and rounded correctly.
    double at_run_time(double x) {
        const volatile double held = x;
        return held;
    }


    /// MuTap's aec_chain_preset (postfilter.h at c6ce7a7), its canceller's fields and its chain's
    /// latch and rescues, written again from its source: each field in double, then rounded once
    /// to the format, as MuTap's preset makes them.
    template <typename S>
    struct mutap_preset {
        S             noise_smoothing;
        S             uncertainty_decay;
        S             novelty_smoothing;
        S             novelty_floor;
        S             narrowband_guard;
        std::uint32_t narrowband_hold;
        std::uint32_t rescue_hold;
        std::uint32_t rescue_cooldown;
        std::uint32_t shadow_hold;
    };


    template <typename S>
    mutap_preset<S> mutap_preset_at(std::size_t block, double rate) {
        const double ratio  = (static_cast<double>(block) / rate) / (256.0 / 48000.0);
        const double hop_ms = 1000.0 * static_cast<double>(block) / rate;
        const bool   band   = hop_ms >= 6.0 && hop_ms <= 12.0;
        const bool   guard  = std::is_same<S, float>::value;
        const auto   count  = [ratio](double n, std::uint32_t least) {
            const auto c = static_cast<std::uint32_t>(n / ratio);
            return c < least ? least : c;
        };
        return {static_cast<S>(std::pow(0.9, at_run_time(ratio))),
                band ? S(0.5) : S(1),
                band ? S(0.8) : S(0),
                band ? S(0.1) : S(0),
                guard ? S(0.8) : S(0),
                guard ? count(187.0, 8) : 187u,
                count(24.0, 4),
                count(375.0, 16),
                count(56.0, 6)};
    }


    /// Units in the last place between two values of a format.
    template <typename S>
    long ulps(S a, S b) {
        using bits = std::conditional_t<std::is_same<S, float>::value, std::int32_t, std::int64_t>;
        bits x     = 0;
        bits y     = 0;
        std::memcpy(&x, &a, sizeof a);
        std::memcpy(&y, &b, sizeof b);
        return static_cast<long>(x > y ? x - y : y - x);
    }


    /// The difference between two counts.
    long apart(std::uint32_t a, std::uint32_t b) {
        return a > b ? static_cast<long>(a - b) : static_cast<long>(b - a);
    }


    /// Whether two designs' numbers are the same, member by member.
    template <typename S>
    bool same_numbers(const catenae::canceller_numbers<S>& a, const catenae::canceller_numbers<S>& b) {
        const auto bits = [](S x, S y) { return std::memcmp(&x, &y, sizeof x) == 0; };
        return bits(a.transition, b.transition) && bits(a.noise_smoothing, b.noise_smoothing)
               && bits(a.initial_uncertainty, b.initial_uncertainty) && bits(a.uncertainty_decay, b.uncertainty_decay)
               && bits(a.regularization, b.regularization) && bits(a.transient_floor, b.transient_floor)
               && bits(a.novelty_smoothing, b.novelty_smoothing) && bits(a.novelty_floor, b.novelty_floor)
               && bits(a.narrowband_guard, b.narrowband_guard) && a.narrowband_hold == b.narrowband_hold
               && a.adapt == b.adapt && a.constrained == b.constrained && bits(a.converge_ratio, b.converge_ratio)
               && a.converge_hold == b.converge_hold && bits(a.activity_ratio, b.activity_ratio)
               && bits(a.rescue_drop_ratio, b.rescue_drop_ratio) && a.rescue_hold == b.rescue_hold
               && a.rescue_cooldown == b.rescue_cooldown && bits(a.shadow_transition, b.shadow_transition)
               && bits(a.shadow_ratio, b.shadow_ratio) && a.shadow_hold == b.shadow_hold;
    }


    /// A design of one reference and one microphone in blocks of 256, made from `s`, or its status.
    template <typename S>
    catenae::expected<catenae::canceller_design<S, 1, 1, 256>, status> made(const spec<S>& s) {
        return catenae::canceller_design<S, 1, 1, 256>::make(s);
    }


    /// Whether `s` is refused, and with what.
    template <typename S>
    bool refused_with(const spec<S>& s, status why) {
        const auto d = made(s);
        return !d.has_value() && d.error() == why;
    }

    // @relation(CAT-CANCELLER-DESIGN-001, scope=function)
    TYPED_TEST(canceller_design_formats, EchoIsMutapsPresetAtItsCalibration) {
        using S          = TypeParam;
        constexpr auto e = spec<S>::echo(S(48000));
        EXPECT_EQ(e.sample_rate, S(48000));
        EXPECT_EQ(e.calibration_hop, S(256) / S(48000));
        EXPECT_TRUE(e.adapt);
        EXPECT_TRUE(e.constrained);
        EXPECT_EQ(e.transition, S(0.9998));
        EXPECT_EQ(e.noise_smoothing, S(0.9));
        EXPECT_EQ(e.initial_uncertainty, S(10));
        EXPECT_EQ(e.uncertainty_decay, S(0.5));
        EXPECT_EQ(e.regularization, S(1e-12));
        EXPECT_EQ(e.transient_floor, S(0));
        EXPECT_EQ(e.novelty_smoothing, S(0.8));
        EXPECT_EQ(e.novelty_floor, S(0.1));
        EXPECT_EQ(e.prior_band_low, S(0.006));
        EXPECT_EQ(e.prior_band_high, S(0.012));
        EXPECT_EQ(e.narrowband_guard, (std::is_same<S, float>::value ? S(0.8) : S(0)));
        EXPECT_EQ(e.narrowband_hold, 187u);
        EXPECT_EQ(e.converge_ratio, S(0.9));
        EXPECT_EQ(e.converge_hold, 20u);
        EXPECT_EQ(e.activity_ratio, S(16));
        EXPECT_EQ(e.rescue_drop_ratio, S(0.5));
        EXPECT_EQ(e.rescue_hold, 24u);
        EXPECT_EQ(e.rescue_cooldown, 375u);
        EXPECT_EQ(e.shadow_transition, S(0.999));
        EXPECT_EQ(e.shadow_ratio, S(2));
        EXPECT_EQ(e.shadow_hold, 56u);
    }

    // At the calibration hop nothing is rescaled: the design is the spec's numbers, the priors off.
    // @relation(CAT-CANCELLER-DESIGN-002, scope=function)
    TYPED_TEST(canceller_design_formats, AtTheCalibrationHopNothingMoves) {
        using S      = TypeParam;
        const auto d = made(spec<S>::echo(S(48000)));
        ASSERT_TRUE(d.has_value());
        const auto& n = d->numbers();
        EXPECT_EQ(n.transition, S(0.9998));
        EXPECT_EQ(n.noise_smoothing, S(0.9));
        EXPECT_EQ(n.initial_uncertainty, S(10));
        EXPECT_EQ(n.uncertainty_decay, S(1)) << "5.33 ms is outside the prior band";
        EXPECT_EQ(n.novelty_smoothing, S(0));
        EXPECT_EQ(n.novelty_floor, S(0));
        EXPECT_EQ(n.rescue_hold, 24u);
        EXPECT_EQ(n.rescue_cooldown, 375u);
        EXPECT_EQ(n.shadow_hold, 56u);
        EXPECT_EQ(n.converge_hold, 20u) << "the latch's hold is not rescaled";
        EXPECT_EQ(n.narrowband_hold, (std::is_same<S, float>::value ? 187u : 0u));
    }

    // make() against MuTap's preset at the geometries MuTap certifies and around them: in double
    // field for field; in float the noise smoothing within 9 units in the last place and each count
    // within 1. The spec's 0.9 is a float, 0.9f, and is raised to the ratio of the hops, so its
    // error grows with the ratio: 1 ulp at a ratio of 2, 9 at 24 (8 kHz and block 1024), measured.
    // @relation(CAT-CANCELLER-DESIGN-002, scope=function)
    // @relation(CAT-CANCELLER-DESIGN-007, scope=function)
    TYPED_TEST(canceller_design_formats, MakeIsMutapsPresetWithinItsLimit) {
        using S                    = TypeParam;
        constexpr bool    exact    = std::is_same<S, double>::value;
        const double      rates[]  = {8000.0, 16000.0, 22050.0, 24000.0, 32000.0, 44100.0, 48000.0, 96000.0};
        const std::size_t blocks[] = {64, 128, 256, 512, 1024};
        long              worst    = 0;
        long              counts   = 0;
        for (const double rate : rates) {
            for (const std::size_t block : blocks) {
                const mutap_preset<S> want = mutap_preset_at<S>(block, rate);
                const auto            s    = spec<S>::echo(static_cast<S>(rate));
                const auto            n    = [&]() {
                    switch (block) {
                    case 64:
                        return catenae::canceller_design<S, 1, 1, 64>::make(s)->numbers();
                    case 128:
                        return catenae::canceller_design<S, 1, 1, 128>::make(s)->numbers();
                    case 256:
                        return catenae::canceller_design<S, 1, 1, 256>::make(s)->numbers();
                    case 512:
                        return catenae::canceller_design<S, 1, 1, 512>::make(s)->numbers();
                    default:
                        return catenae::canceller_design<S, 1, 1, 1024>::make(s)->numbers();
                    }
                }();
                const long f = ulps(n.noise_smoothing, want.noise_smoothing);
                worst        = f > worst ? f : worst;
                EXPECT_EQ(n.uncertainty_decay, want.uncertainty_decay) << rate << " Hz, block " << block;
                EXPECT_EQ(n.novelty_smoothing, want.novelty_smoothing) << rate << " Hz, block " << block;
                EXPECT_EQ(n.novelty_floor, want.novelty_floor) << rate << " Hz, block " << block;
                EXPECT_EQ(n.narrowband_guard, want.narrowband_guard) << rate << " Hz, block " << block;
                const long c[] = {apart(n.rescue_hold, want.rescue_hold),
                                  apart(n.rescue_cooldown, want.rescue_cooldown),
                                  apart(n.shadow_hold, want.shadow_hold),
                                  n.narrowband_guard > S(0) ? apart(n.narrowband_hold, want.narrowband_hold) : 0L};
                for (const long k : c) {
                    counts = k > counts ? k : counts;
                }
                if (exact) {
                    EXPECT_EQ(f, 0) << rate << " Hz, block " << block;
                    EXPECT_EQ(c[0] + c[1] + c[2] + c[3], 0) << rate << " Hz, block " << block;
                }
            }
        }
        std::printf("[ canceller design ] %s: noise smoothing %ld ulps from MuTap's at worst, counts %ld apart\n",
                    exact ? "double" : "float", worst, counts);
        EXPECT_LE(worst, exact ? 0 : 9);
        EXPECT_LE(counts, exact ? 0 : 1);
    }

    // @relation(CAT-CANCELLER-DESIGN-003, scope=function)
    TYPED_TEST(canceller_design_formats, ANonFiniteNumberOrNoRateIsInvalid) {
        using S        = TypeParam;
        const S    nan = std::numeric_limits<S>::quiet_NaN();
        const S    inf = std::numeric_limits<S>::infinity();
        const auto e   = spec<S>::echo(S(48000));
        EXPECT_TRUE(refused_with(e.with_transition(nan), status::invalid_argument));
        EXPECT_TRUE(refused_with(e.with_regularization(inf), status::invalid_argument));
        EXPECT_TRUE(refused_with(e.with_shadow_ratio(-inf), status::invalid_argument));
        EXPECT_TRUE(refused_with(e.with_prior_band_high(nan), status::invalid_argument));
        EXPECT_TRUE(refused_with(e.with_sample_rate(S(0)), status::invalid_argument));
        EXPECT_TRUE(refused_with(e.with_sample_rate(S(-48000)), status::invalid_argument));
        EXPECT_TRUE(refused_with(e.with_calibration_hop(S(0)), status::invalid_argument));
        EXPECT_TRUE(made(e).has_value());
    }

    // MuTap's FdKalmanConfigValidation.RejectsBadConfigs, each a status (its block of 100 and its
    // partitions of 0 are the stage's static assertions), and the rest of its domains.
    // @relation(CAT-CANCELLER-DESIGN-004, scope=function)
    TYPED_TEST(canceller_design_formats, OutsideMutapsDomainsIsOutOfRange) {
        using S      = TypeParam;
        const auto e = spec<S>::echo(S(48000));
        EXPECT_TRUE(refused_with(e.with_transition(S(1.5)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_transition(S(0)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_noise_smoothing(S(1)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_initial_uncertainty(S(0)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_transient_floor(S(-1)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_regularization(S(0)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_novelty_smoothing(S(1)).with_sample_rate(S(32000)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_novelty_floor(S(1.5)).with_sample_rate(S(32000)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_uncertainty_decay(S(0)).with_sample_rate(S(32000)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_narrowband_guard(S(1.5)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_converge_hold(0), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_shadow_transition(S(0)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_activity_ratio(S(-1)), status::out_of_range));
        // A cooldown of 375 at a hop 1.9e8 times shorter than its calibration's: past 2^32 - 1.
        EXPECT_TRUE(refused_with(e.with_calibration_hop(S(1e6)), status::out_of_range));
        // The priors outside their band are off, so a decay out of range there is not read.
        EXPECT_TRUE(made(e.with_uncertainty_decay(S(0))).has_value());
    }

    // @relation(CAT-CANCELLER-DESIGN-005, scope=function)
    TYPED_TEST(canceller_design_formats, AGuardOrADiscountAtTwoReferencesIsUnsupported) {
        using S       = TypeParam;
        using two     = catenae::canceller_design<S, 2, 1, 128>;
        const auto at = catenae::canceller_spec<S, 2, 1>::echo(S(16000)); // 8 ms: the novelty discount on
        EXPECT_EQ(two::make(at).error(), status::unsupported);
        EXPECT_EQ(two::make(at.with_novelty_smoothing(S(0)).with_narrowband_guard(S(0.8))).error(),
                  status::unsupported);
        EXPECT_TRUE(two::make(at.with_novelty_smoothing(S(0)).with_narrowband_guard(S(0))).has_value());
    }

    // @relation(CAT-CANCELLER-DESIGN-006, scope=function)
    TYPED_TEST(canceller_design_formats, ATableIsCheckedAsMakesResultIs) {
        using S      = TypeParam;
        using design = catenae::canceller_design<S, 1, 1, 256>;
        constexpr catenae::canceller_numbers<S> good{S(0.9998), S(0.9), S(10), S(1), S(1e-12), S(0),   S(0),
                                                     S(0),      S(0.8), 187u,  true, true,     S(0.9), 20u,
                                                     S(16),     S(0.5), 24u,   375u, S(0.999), S(2),   56u};
        constexpr design                        constant = design::from_table(good);
        static_assert(constant.numbers().narrowband_hold == 187u, "a table that is a design's makes a constant");
        const auto made_one = made(spec<S>::echo(S(48000)).with_narrowband_guard(S(0.8)));
        ASSERT_TRUE(made_one.has_value());
        EXPECT_TRUE(same_numbers(made_one->numbers(), constant.numbers())) << "make() at the calibration is this table";
        const auto rejects = [](const catenae::canceller_numbers<S>& n) {
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design::from_table(n)));
        };
        auto n       = good;
        n.transition = std::numeric_limits<S>::quiet_NaN();
        rejects(n);
        n            = good;
        n.transition = S(0);
        rejects(n);
        n                 = good;
        n.noise_smoothing = S(1);
        rejects(n);
        n                 = good;
        n.narrowband_hold = 0;
        rejects(n);
        n             = good;
        n.rescue_hold = 0;
        rejects(n);
        using two = catenae::canceller_design<S, 2, 1, 256>;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(two::from_table(good)));
    }

} // namespace
