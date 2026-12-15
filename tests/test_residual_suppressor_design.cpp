/// @file test_residual_suppressor_design.cpp
/// @brief The residual suppressor's design (include/catenae/residual_suppressor_design.h): MuTap's
/// defaults and echo preset, the rescaling against MuTap's, the tail it counts, what is refused,
/// and a table.
//
// Copyright 2026 Timothy Place
//
// MuTap's preset is written again here from its source (postfilter.h's aec_chain_preset at c6ce7a7,
// NOTICE.md), each field in double and then rounded once to the format, as MuTap makes it.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>

#include <gtest/gtest.h>

#include "catenae/check.h"
#include "catenae/residual_suppressor_design.h"
#include "catenae_test/check_trap.h"

namespace {

    template <typename T>
    class suppressor_design_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(suppressor_design_formats,
                     formats, ); // the empty name generator: Clang asks for the third argument

    using catenae::status;

    template <typename S>
    using spec = catenae::residual_suppressor_spec<S>;

    template <typename S, std::size_t Hop>
    using design = catenae::residual_suppressor_design<S, Hop, 8>;

    /// `x`, as the compiler cannot know it: the C library's `pow` is then called here, where a
    /// constant argument would be folded and rounded correctly.
    double at_run_time(double x) {
        const volatile double held = x;
        return held;
    }


    /// MuTap's suppressor's numbers under its echo preset (postfilter.h's aec_chain_preset and the
    /// suppressor's constructor at c6ce7a7): each smoothing raised in double from the format's
    /// default and rounded, each count truncated and at least 8, the low band's bins one past its
    /// edge, the bias interpolated and clamped in double.
    template <typename S>
    struct mutap_preset {
        S             leakage_smoothing;
        S             gain_attack;
        S             gain_release;
        S             floor_smoothing;
        S             floor_bias;
        std::uint32_t floor_window;
        std::uint32_t low_band_bins;
        std::uint32_t low_band_certify;
    };


    template <typename S>
    mutap_preset<S> mutap_preset_at(std::size_t hop, double rate) {
        const double ratio  = at_run_time((static_cast<double>(hop) / rate) / (256.0 / 48000.0));
        const auto   raised = [ratio](S f) { return static_cast<S>(std::pow(static_cast<double>(f), ratio)); };
        const auto   count  = [ratio](double n) {
            const auto c = static_cast<std::uint32_t>(n / ratio);
            return c < 8u ? 8u : c;
        };
        const double bias = 4.0 + 0.8 * (ratio - 1.0);
        return {raised(S(0.95)),
                raised(S(0.98)),
                raised(S(0.85)),
                raised(S(0.9)),
                static_cast<S>(bias < 3.0 ? 3.0 : (bias > 5.6 ? 5.6 : bias)),
                count(128.0),
                static_cast<std::uint32_t>(300.0 * static_cast<double>(8 * hop) / rate) + 1u,
                count(56.0)};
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


    /// The worst a geometry's numbers stand from MuTap's: smoothings and bias in units in the last
    /// place, counts apart.
    struct distance {
        long smoothing;
        long counts;
    };


    /// The echo preset's numbers at `Hop` against MuTap's at each rate.
    template <typename S, std::size_t Hop>
    distance against_mutap(const double (&rates)[8]) {
        distance worst{0, 0};
        for (const double rate : rates) {
            const auto made = design<S, Hop>::from_spec(spec<S>::echo(static_cast<S>(rate), Hop));
            EXPECT_TRUE(made.has_value()) << rate << " Hz, hop " << Hop;
            if (!made) {
                continue;
            }
            const auto&           n    = made->numbers();
            const mutap_preset<S> want = mutap_preset_at<S>(Hop, rate);
            const long s[] = {ulps(n.leakage_smoothing, want.leakage_smoothing), ulps(n.gain_attack, want.gain_attack),
                              ulps(n.gain_release, want.gain_release), ulps(n.floor_smoothing, want.floor_smoothing),
                              ulps(n.floor_bias, want.floor_bias)};
            const long c[] = {apart(n.floor_window, want.floor_window), apart(n.low_band_bins, want.low_band_bins),
                              apart(n.low_band_certify, want.low_band_certify)};
            for (const long x : s) {
                worst.smoothing = x > worst.smoothing ? x : worst.smoothing;
            }
            for (const long x : c) {
                worst.counts = x > worst.counts ? x : worst.counts;
            }
            EXPECT_EQ(n.converge_hold, 20u) << "the guard's hold is not rescaled";
        }
        return worst;
    }


    /// The larger of two distances, member by member.
    distance worse(distance a, distance b) {
        return {a.smoothing > b.smoothing ? a.smoothing : b.smoothing, a.counts > b.counts ? a.counts : b.counts};
    }


    // ------------------------------------------------------------------------------ the spec

    // @relation(CAT-RESIDUAL-SUPPRESSOR-DESIGN-001, scope=function)
    TYPED_TEST(suppressor_design_formats, TheDefaultsAndTheEchoPresetAreMutaps) {
        using sample    = TypeParam;
        const auto d    = spec<sample>::defaults(sample(48000));
        const auto e256 = spec<sample>::echo(sample(48000), 256);
        const auto e128 = spec<sample>::echo(sample(16000), 128);
        EXPECT_EQ(d.max_suppression_db, sample(40));
        EXPECT_EQ(d.over_subtraction, sample(1.2));
        EXPECT_EQ(d.leakage_smoothing, sample(0.95));
        EXPECT_EQ(d.leakage_gate, sample(0.9));
        EXPECT_EQ(d.gain_attack, sample(0.98));
        EXPECT_EQ(d.gain_release, sample(0.85));
        EXPECT_EQ(d.release_snap, sample(4));
        EXPECT_EQ(d.low_band_hz, sample(0));
        EXPECT_EQ(d.floor_smoothing, sample(0.9));
        EXPECT_EQ(d.floor_window, 128u);
        EXPECT_EQ(d.floor_bias, sample(4));
        EXPECT_TRUE(d.comfort_noise);
        EXPECT_EQ(d.seed, 0x2545F491u);
        EXPECT_EQ(d.guard_attenuation_db, sample(0));
        EXPECT_EQ(e256.low_band_hz, sample(300));
        EXPECT_EQ(e256.low_band_cap_db, sample(1.5));
        EXPECT_EQ(e256.floor_bias, sample(4));
        EXPECT_EQ(e256.guard_attenuation_db, sample(14));
        EXPECT_EQ(e256.activity_ratio, sample(16));
        EXPECT_EQ(e256.converge_ratio, sample(0.9));
        EXPECT_EQ(e256.converge_hold, 20u);
        EXPECT_NEAR(static_cast<double>(e128.floor_bias), 4.4, 1e-6) << "r = 1.5";
        EXPECT_EQ(spec<sample>::echo(sample(8000), 1024).floor_bias, sample(5.6)) << "held at 5.6";
        EXPECT_NEAR(static_cast<double>(spec<sample>::echo(sample(96000), 64).floor_bias), 3.3, 1e-6) << "r = 1/8";
    }

    // At the calibration hop nothing is rescaled; the levels are 10^(-dB / 20); the low band's
    // edge at 300 Hz is 12.8 bins of a segment of 2048 frames at 48 kHz, so 13 bins are below it.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-DESIGN-002, scope=function)
    TYPED_TEST(suppressor_design_formats, AtTheCalibrationHopNothingMoves) {
        using sample    = TypeParam;
        const auto s    = spec<sample>::echo(sample(48000), 256);
        const auto made = design<sample, 256>::from_spec(s);
        ASSERT_TRUE(made.has_value());
        const auto& n = made->numbers();
        EXPECT_EQ(n.leakage_smoothing, s.leakage_smoothing);
        EXPECT_EQ(n.gain_attack, s.gain_attack);
        EXPECT_EQ(n.gain_release, s.gain_release);
        EXPECT_EQ(n.floor_smoothing, s.floor_smoothing);
        EXPECT_EQ(n.floor_window, 128u);
        EXPECT_EQ(n.low_band_certify, 56u);
        EXPECT_EQ(n.low_band_bins, 13u);
        EXPECT_NEAR(static_cast<double>(n.suppression_floor), 0.01, 1e-9);
        EXPECT_NEAR(static_cast<double>(n.low_band_floor), std::pow(10.0, -1.5 / 20.0), 1e-7);
        EXPECT_NEAR(static_cast<double>(n.guard_loss), std::pow(10.0, -14.0 / 20.0), 1e-7);
        EXPECT_EQ(n.converge_hold, 20u);
        EXPECT_EQ(n.seed, 0x2545F491u);
        const auto off = design<sample, 256>::from_spec(spec<sample>::defaults(sample(48000)));
        ASSERT_TRUE(off.has_value());
        EXPECT_EQ(off->numbers().guard_loss, sample(1)) << "a guard of 0 dB is none";
        EXPECT_EQ(off->numbers().low_band_bins, 0u) << "no low band";
    }

    // Against MuTap's preset at 8 to 96 kHz and hops of 64 to 1024: in double field for field, in
    // float each count MuTap's and each smoothing and the bias within 10 units in the last place.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-DESIGN-002, CAT-RESIDUAL-SUPPRESSOR-DESIGN-006, scope=function)
    TYPED_TEST(suppressor_design_formats, FromSpecIsMutapsPresetWithinItsLimit) {
        using sample           = TypeParam;
        constexpr bool exact   = std::is_same<sample, double>::value;
        const double   rates[] = {8000.0, 16000.0, 22050.0, 24000.0, 32000.0, 44100.0, 48000.0, 96000.0};
        distance       worst   = against_mutap<sample, 64>(rates);
        worst                  = worse(worst, against_mutap<sample, 128>(rates));
        worst                  = worse(worst, against_mutap<sample, 256>(rates));
        worst                  = worse(worst, against_mutap<sample, 512>(rates));
        worst                  = worse(worst, against_mutap<sample, 1024>(rates));
        std::printf("[ suppressor design ] %s: the smoothings and the bias %ld ulps from MuTap's at worst, counts "
                    "%ld apart\n",
                    exact ? "double" : "float", worst.smoothing, worst.counts);
        EXPECT_LE(worst.smoothing, exact ? 0 : 10);
        EXPECT_EQ(worst.counts, 0);
    }

    // In float the ratio of a hop of 256 at 16 kHz to the calibration hop is 3.0000002, and a floor's
    // window of 129 and a certification of 57 come to 42.999996 and 18.999998 hops: each within 64
    // units in its last place of the whole number above, and taken as it, as double's 43 and 19. A
    // calibration hop 2^-15 shorter puts them 0.0013 and 0.00058 below it, past that slack, and they
    // are truncated. In double, which truncates as MuTap's preset does, a calibration hop 2^-45
    // shorter puts them 1.2e-12 and 5.4e-13 below, and they are truncated too.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-DESIGN-002, scope=function)
    TYPED_TEST(suppressor_design_formats, ACountJustBelowAWholeNumberIsThatNumberInFloatAlone) {
        using sample            = TypeParam;
        constexpr bool in_float = std::is_same<sample, float>::value;
        const auto     echo = spec<sample>::echo(sample(16000), 256).with_floor_window(129u).with_low_band_certify(57u);
        const sample   shorter  = echo.calibration_hop * (sample(1) - sample(in_float ? 0x1p-15 : 0x1p-45));
        const auto     at       = design<sample, 256>::from_spec(echo);
        const auto     short_at = design<sample, 256>::from_spec(echo.with_calibration_hop(shorter));
        ASSERT_TRUE(at.has_value() && short_at.has_value());
        EXPECT_EQ(at->numbers().floor_window, 43u);
        EXPECT_EQ(at->numbers().low_band_certify, 19u);
        EXPECT_EQ(short_at->numbers().floor_window, 42u);
        EXPECT_EQ(short_at->numbers().low_band_certify, 18u);
    }

    // The tail: the comfort fill's floor falls from at most its bias times the segment's frames
    // squared by the floor's smoothing a hop once the segment holds zeros. The count is the hops
    // that fall in double takes to pass 2^-40, and at most two more; without the fill, the
    // segment's hops and one.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-DESIGN-003, scope=function)
    TYPED_TEST(suppressor_design_formats, TheTailIsCountedFromTheFloorsBound) {
        using sample = TypeParam;
        for (const double rate : {16000.0, 48000.0}) {
            const auto s    = spec<sample>::echo(static_cast<sample>(rate), 256);
            const auto made = design<sample, 256>::from_spec(s);
            ASSERT_TRUE(made.has_value());
            const auto&   n     = made->numbers();
            double        level = static_cast<double>(n.floor_bias) * 2048.0 * 2048.0;
            std::uint32_t fell  = 0;
            while (level >= std::ldexp(1.0, -40)) {
                level *= static_cast<double>(n.floor_smoothing);
                ++fell;
            }
            std::printf("[ suppressor design ] %s at %.0f Hz: %lu hops of tail, %lu to fall\n",
                        std::is_same<sample, float>::value ? "float" : "double", rate,
                        static_cast<unsigned long>(n.tail_hops), static_cast<unsigned long>(fell));
            EXPECT_GE(n.tail_hops, 8u + fell) << rate;
            EXPECT_LE(n.tail_hops, 8u + fell + 2u) << rate;
            const auto quiet = design<sample, 256>::from_spec(s.with_comfort_noise(false));
            ASSERT_TRUE(quiet.has_value());
            EXPECT_EQ(quiet->numbers().tail_hops, 9u) << "the segment's and one";
        }
    }

    // ------------------------------------------------------------------------------ what is refused

    // @relation(CAT-RESIDUAL-SUPPRESSOR-DESIGN-004, scope=function)
    TYPED_TEST(suppressor_design_formats, ANonFiniteNumberOrNoRateIsInvalid) {
        using sample     = TypeParam;
        using d          = design<sample, 256>;
        const sample nan = std::numeric_limits<sample>::quiet_NaN();
        const sample inf = std::numeric_limits<sample>::infinity();
        const auto   e   = spec<sample>::echo(sample(48000), 256);
        EXPECT_EQ(d::from_spec(e.with_sample_rate(nan)).error(), status::invalid_argument);
        EXPECT_EQ(d::from_spec(e.with_sample_rate(sample(0))).error(), status::invalid_argument);
        EXPECT_EQ(d::from_spec(e.with_calibration_hop(sample(-1))).error(), status::invalid_argument);
        EXPECT_EQ(d::from_spec(e.with_over_subtraction(inf)).error(), status::invalid_argument);
        EXPECT_EQ(d::from_spec(e.with_floor_bias(nan)).error(), status::invalid_argument);
        EXPECT_EQ(d::from_spec(e.with_guard_attenuation_db(-inf)).error(), status::invalid_argument);
    }

    // @relation(CAT-RESIDUAL-SUPPRESSOR-DESIGN-004, scope=function)
    TYPED_TEST(suppressor_design_formats, ANumberOutsideMutapsDomainIsOutOfRange) {
        using sample = TypeParam;
        using d      = design<sample, 256>;
        const auto e = spec<sample>::echo(sample(48000), 256);
        EXPECT_EQ(d::from_spec(e.with_max_suppression_db(sample(0))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_over_subtraction(sample(0.5))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_leakage_smoothing(sample(1))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_leakage_gate(sample(-0.1))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_gain_attack(sample(1))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_gain_release(sample(-1))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_release_snap(sample(-1))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_low_band_hz(sample(-1))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_low_band_cap_db(sample(-1))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_floor_smoothing(sample(1))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_floor_window(0u)).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_floor_bias(sample(0))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_guard_attenuation_db(sample(-1))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_activity_ratio(sample(-1))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_converge_ratio(sample(-1))).error(), status::out_of_range);
        EXPECT_EQ(d::from_spec(e.with_converge_hold(0u)).error(), status::out_of_range);
        // A window of 2^32 - 1 hops at the calibration hop is 2^36 hops of 16 frames.
        using short_hop = design<sample, 16>;
        EXPECT_EQ(short_hop::from_spec(e.with_floor_window(4294967295u)).error(), status::out_of_range);
        const auto wide = d::from_spec(e.with_low_band_hz(sample(96000)));
        ASSERT_TRUE(wide.has_value()) << "an edge past Nyquist caps every bin";
        EXPECT_EQ(wide->numbers().low_band_bins, 1025u);
    }

    // ------------------------------------------------------------------------------ a table

    // @relation(CAT-RESIDUAL-SUPPRESSOR-DESIGN-005, scope=function)
    TYPED_TEST(suppressor_design_formats, ATableIsCheckedAndKept) {
        using sample    = TypeParam;
        using d         = design<sample, 256>;
        const auto made = d::from_spec(spec<sample>::echo(sample(48000), 256));
        ASSERT_TRUE(made.has_value());
        const auto table = d::from_table(made->numbers());
        EXPECT_EQ(std::memcmp(&table.numbers(), &made->numbers(), sizeof table.numbers()), 0);
        auto n              = made->numbers();
        n.leakage_smoothing = sample(1);
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(n)));
        n           = made->numbers();
        n.tail_hops = 7;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(n)));
        n               = made->numbers();
        n.low_band_bins = 1026;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(n)));
    }

} // namespace
