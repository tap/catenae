/// @file test_canceller_design.cpp
/// @brief The canceller's design (include/catenae/canceller_design.h): the echo preset, its
/// rescaling against MuTap's, what is refused, and a table; the NLMS core's the same.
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
    mutap_preset<S> mutap_preset_at(std::size_t hop, double rate) {
        const double ratio  = (static_cast<double>(hop) / rate) / (256.0 / 48000.0);
        const double hop_ms = 1000.0 * static_cast<double>(hop) / rate;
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


    /// A design of one reference and one microphone in hops of 256, made from `s`, or its status.
    template <typename S>
    catenae::expected<catenae::canceller_design<S, 1, 1, 256>, status> made(const spec<S>& s) {
        return catenae::canceller_design<S, 1, 1, 256>::from_spec(s);
    }


    /// Whether `s` is refused, and with what.
    template <typename S>
    bool refused_with(const spec<S>& s, status why) {
        const auto d = made(s);
        return !d.has_value() && d.error() == why;
    }


    /// The numbers from_spec() gives `s` at one reference, one microphone and a hop of 64 to 1024.
    template <typename S>
    catenae::canceller_numbers<S> numbers_at(std::size_t hop, const spec<S>& s) {
        switch (hop) {
        case 64:
            return catenae::canceller_design<S, 1, 1, 64>::from_spec(s)->numbers();
        case 128:
            return catenae::canceller_design<S, 1, 1, 128>::from_spec(s)->numbers();
        case 256:
            return catenae::canceller_design<S, 1, 1, 256>::from_spec(s)->numbers();
        case 512:
            return catenae::canceller_design<S, 1, 1, 512>::from_spec(s)->numbers();
        default:
            return catenae::canceller_design<S, 1, 1, 1024>::from_spec(s)->numbers();
        }
    }


    /// The near-end smoothing as pow over the designer's own inputs gives it, rounded to S: the
    /// hop and its ratio in S, as the designer computes them, then the power in double.
    template <typename S>
    S smoothing_by_pow(std::size_t hop, const spec<S>& s) {
        const S seconds = static_cast<S>(hop) / s.sample_rate;
        const S ratio   = seconds / s.calibration_hop;
        return static_cast<S>(std::pow(static_cast<double>(s.noise_smoothing), static_cast<double>(ratio)));
    }


    /// The largest distance of a design's rescaled counts from MuTap's, the narrowband hold's only
    /// where the guard is on.
    template <typename S>
    long counts_apart(const catenae::canceller_numbers<S>& n, const mutap_preset<S>& want) {
        const long c[]  = {apart(n.rescue_hold, want.rescue_hold), apart(n.rescue_cooldown, want.rescue_cooldown),
                           apart(n.shadow_hold, want.shadow_hold),
                          n.narrowband_guard > S(0) ? apart(n.narrowband_hold, want.narrowband_hold) : 0L};
        long       most = 0;
        for (const long k : c) {
            most = k > most ? k : most;
        }
        return most;
    }

    // @relation(CAT-CANCELLER-DESIGN-001, scope=function)
    TYPED_TEST(canceller_design_formats, EchoIsMutapsPresetAtItsCalibration) {
        using sample     = TypeParam;
        constexpr auto e = spec<sample>::echo(sample(48000));
        EXPECT_EQ(e.sample_rate, sample(48000));
        EXPECT_EQ(e.calibration_hop, sample(256) / sample(48000));
        EXPECT_TRUE(e.adapt);
        EXPECT_TRUE(e.constrained);
        EXPECT_EQ(e.transition, sample(0.9998));
        EXPECT_EQ(e.noise_smoothing, sample(0.9));
        EXPECT_EQ(e.initial_uncertainty, sample(10));
        EXPECT_EQ(e.uncertainty_decay, sample(0.5));
        EXPECT_EQ(e.regularization, sample(1e-12));
        EXPECT_EQ(e.transient_floor, sample(0));
        EXPECT_EQ(e.novelty_smoothing, sample(0.8));
        EXPECT_EQ(e.novelty_floor, sample(0.1));
        EXPECT_EQ(e.prior_band_low, sample(0.006));
        EXPECT_EQ(e.prior_band_high, sample(0.012));
        EXPECT_EQ(e.narrowband_guard, (std::is_same<sample, float>::value ? sample(0.8) : sample(0)));
        EXPECT_EQ(e.narrowband_hold, 187u);
        EXPECT_EQ(e.converge_ratio, sample(0.9));
        EXPECT_EQ(e.converge_hold, 20u);
        EXPECT_EQ(e.activity_ratio, sample(16));
        EXPECT_EQ(e.rescue_drop_ratio, sample(0.5));
        EXPECT_EQ(e.rescue_hold, 24u);
        EXPECT_EQ(e.rescue_cooldown, 375u);
        EXPECT_EQ(e.shadow_transition, sample(0.999));
        EXPECT_EQ(e.shadow_ratio, sample(2));
        EXPECT_EQ(e.shadow_hold, 56u);
    }

    // At the calibration hop nothing is rescaled: the design is the spec's numbers, the priors off.
    // @relation(CAT-CANCELLER-DESIGN-002, scope=function)
    TYPED_TEST(canceller_design_formats, AtTheCalibrationHopNothingMoves) {
        using sample = TypeParam;
        const auto d = made(spec<sample>::echo(sample(48000)));
        ASSERT_TRUE(d.has_value());
        const auto& n = d->numbers();
        EXPECT_EQ(n.transition, sample(0.9998));
        EXPECT_EQ(n.noise_smoothing, sample(0.9));
        EXPECT_EQ(n.initial_uncertainty, sample(10));
        EXPECT_EQ(n.uncertainty_decay, sample(1)) << "5.33 ms is outside the prior band";
        EXPECT_EQ(n.novelty_smoothing, sample(0));
        EXPECT_EQ(n.novelty_floor, sample(0));
        EXPECT_EQ(n.rescue_hold, 24u);
        EXPECT_EQ(n.rescue_cooldown, 375u);
        EXPECT_EQ(n.shadow_hold, 56u);
        EXPECT_EQ(n.converge_hold, 20u) << "the latch's hold is not rescaled";
        EXPECT_EQ(n.narrowband_hold, (std::is_same<sample, float>::value ? 187u : 0u));
    }

    // from_spec() against MuTap's preset at the geometries MuTap certifies and around them: in double
    // field for field; in float each count MuTap's, its quotient taken within its slack of the whole
    // number above, and the noise smoothing within 10 units in the last place. The spec's 0.9 is a
    // float, 0.9f, raised to the ratio of the hops, itself a float
    // (24.0000019 at 8 kHz and hop 1024), so the error grows with the ratio: a correctly rounded
    // powf over those inputs is 9 ulps from MuTap's there, and the maths library's powf is held to
    // within 1 of that at each geometry: glibc's and the M55's are 0 from it, the M4's, the M4F's
    // and the M33's 1, which takes the M4's to 10 from MuTap's.
    // @relation(CAT-CANCELLER-DESIGN-002, CAT-CANCELLER-DESIGN-007, scope=function)
    TYPED_TEST(canceller_design_formats, MakeIsMutapsPresetWithinItsLimit) {
        using sample              = TypeParam;
        constexpr bool    exact   = std::is_same<sample, double>::value;
        const double      rates[] = {8000.0, 16000.0, 22050.0, 24000.0, 32000.0, 44100.0, 48000.0, 96000.0};
        const std::size_t hops[]  = {64, 128, 256, 512, 1024};
        long              worst   = 0;
        long              library = 0;
        long              counts  = 0;
        for (const double rate : rates) {
            for (const std::size_t hop : hops) {
                const mutap_preset<sample>               want = mutap_preset_at<sample>(hop, rate);
                const auto                               s    = spec<sample>::echo(static_cast<sample>(rate));
                const catenae::canceller_numbers<sample> n    = numbers_at(hop, s);
                const long                               f    = ulps(n.noise_smoothing, want.noise_smoothing);
                worst                                         = f > worst ? f : worst;
                const long own                                = ulps(n.noise_smoothing, smoothing_by_pow(hop, s));
                library                                       = own > library ? own : library;
                EXPECT_EQ(n.uncertainty_decay, want.uncertainty_decay) << rate << " Hz, hop " << hop;
                EXPECT_EQ(n.novelty_smoothing, want.novelty_smoothing) << rate << " Hz, hop " << hop;
                EXPECT_EQ(n.novelty_floor, want.novelty_floor) << rate << " Hz, hop " << hop;
                EXPECT_EQ(n.narrowband_guard, want.narrowband_guard) << rate << " Hz, hop " << hop;
                const long c = counts_apart(n, want);
                counts       = c > counts ? c : counts;
                EXPECT_EQ(c, 0) << rate << " Hz, hop " << hop;
                if (exact) {
                    EXPECT_EQ(f, 0) << rate << " Hz, hop " << hop;
                }
            }
        }
        std::printf("[ canceller design ] %s: noise smoothing %ld ulps from MuTap's at worst, %ld from pow over "
                    "its inputs, counts %ld apart\n",
                    exact ? "double" : "float", worst, library, counts);
        EXPECT_LE(library, exact ? 0 : 1);
        EXPECT_LE(worst, exact ? 0 : 10);
        EXPECT_EQ(counts, 0);
    }


    // In float the ratio of a hop of 256 at 16 kHz to the calibration hop is 3.0000002, and the
    // rescue's hold of 24 and cooldown of 375 come to 7.9999995 and 124.99999 hops: each within 64
    // units in its last place of the whole number above, and taken as it, MuTap's 8 and 125. A
    // calibration hop 2^-15 shorter puts them 0.00024 and 0.0038 below it, past that slack, and they
    // are truncated. In double, which truncates as MuTap's preset does, a calibration hop 2^-45
    // shorter puts them 2.3e-13 and 3.6e-12 below, and they are truncated too.
    // @relation(CAT-CANCELLER-DESIGN-002, scope=function)
    TYPED_TEST(canceller_design_formats, ACountJustBelowAWholeNumberIsThatNumberInFloatAlone) {
        using sample            = TypeParam;
        constexpr bool in_float = std::is_same<sample, float>::value;
        const auto     echo     = spec<sample>::echo(sample(16000));
        const auto     at       = numbers_at(256, echo);
        const sample   shorter  = echo.calibration_hop * (sample(1) - sample(in_float ? 0x1p-15 : 0x1p-45));
        const auto     short_at = numbers_at(256, echo.with_calibration_hop(shorter));
        EXPECT_EQ(at.rescue_hold, 8u);
        EXPECT_EQ(at.rescue_cooldown, 125u);
        EXPECT_EQ(short_at.rescue_hold, 7u);
        EXPECT_EQ(short_at.rescue_cooldown, 124u);
    }

    // @relation(CAT-CANCELLER-DESIGN-003, scope=function)
    TYPED_TEST(canceller_design_formats, ANonFiniteNumberOrNoRateIsInvalid) {
        using sample     = TypeParam;
        const sample nan = std::numeric_limits<sample>::quiet_NaN();
        const sample inf = std::numeric_limits<sample>::infinity();
        const auto   e   = spec<sample>::echo(sample(48000));
        EXPECT_TRUE(refused_with(e.with_transition(nan), status::invalid_argument));
        EXPECT_TRUE(refused_with(e.with_regularization(inf), status::invalid_argument));
        EXPECT_TRUE(refused_with(e.with_shadow_ratio(-inf), status::invalid_argument));
        EXPECT_TRUE(refused_with(e.with_prior_band_high(nan), status::invalid_argument));
        EXPECT_TRUE(refused_with(e.with_sample_rate(sample(0)), status::invalid_argument));
        EXPECT_TRUE(refused_with(e.with_sample_rate(sample(-48000)), status::invalid_argument));
        EXPECT_TRUE(refused_with(e.with_calibration_hop(sample(0)), status::invalid_argument));
        EXPECT_TRUE(made(e).has_value());
    }

    // MuTap's FdKalmanConfigValidation.RejectsBadConfigs, each a status (its hop of 100 and its
    // partitions of 0 are the stage's static assertions), and the rest of its domains.
    // @relation(CAT-CANCELLER-DESIGN-004, scope=function)
    TYPED_TEST(canceller_design_formats, OutsideMutapsDomainsIsOutOfRange) {
        using sample = TypeParam;
        const auto e = spec<sample>::echo(sample(48000));
        EXPECT_TRUE(refused_with(e.with_transition(sample(1.5)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_transition(sample(0)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_noise_smoothing(sample(1)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_initial_uncertainty(sample(0)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_transient_floor(sample(-1)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_regularization(sample(0)), status::out_of_range));
        EXPECT_TRUE(
            refused_with(e.with_novelty_smoothing(sample(1)).with_sample_rate(sample(32000)), status::out_of_range));
        EXPECT_TRUE(
            refused_with(e.with_novelty_floor(sample(1.5)).with_sample_rate(sample(32000)), status::out_of_range));
        EXPECT_TRUE(
            refused_with(e.with_uncertainty_decay(sample(0)).with_sample_rate(sample(32000)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_narrowband_guard(sample(1.5)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_converge_hold(0), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_shadow_transition(sample(0)), status::out_of_range));
        EXPECT_TRUE(refused_with(e.with_activity_ratio(sample(-1)), status::out_of_range));
        // A cooldown of 375 at a hop 1.9e8 times shorter than its calibration's: past 2^32 - 1.
        EXPECT_TRUE(refused_with(e.with_calibration_hop(sample(1e6)), status::out_of_range));
        // The priors outside their band are off, so a decay out of range there is not read.
        EXPECT_TRUE(made(e.with_uncertainty_decay(sample(0))).has_value());
    }

    // @relation(CAT-CANCELLER-DESIGN-005, scope=function)
    TYPED_TEST(canceller_design_formats, AGuardAndADiscountAtTwoReferencesAreOnesNumbers) {
        using sample   = TypeParam;
        using two      = catenae::canceller_design<sample, 2, 1, 128>;
        using one      = catenae::canceller_design<sample, 1, 1, 128>;
        const auto at2 = catenae::canceller_spec<sample, 2, 1>::echo(sample(16000)); // 8 ms: the novelty discount on
        const auto at1 = catenae::canceller_spec<sample, 1, 1>::echo(sample(16000));
        const auto d2  = two::from_spec(at2.with_narrowband_guard(sample(0.8)));
        const auto d1  = one::from_spec(at1.with_narrowband_guard(sample(0.8)));
        ASSERT_TRUE(d2.has_value());
        ASSERT_TRUE(d1.has_value());
        EXPECT_EQ(d2.value().numbers().novelty_smoothing, d1.value().numbers().novelty_smoothing);
        EXPECT_EQ(d2.value().numbers().novelty_floor, d1.value().numbers().novelty_floor);
        EXPECT_EQ(d2.value().numbers().narrowband_guard, d1.value().numbers().narrowband_guard);
        EXPECT_EQ(d2.value().numbers().narrowband_hold, d1.value().numbers().narrowband_hold);
        EXPECT_GT(d2.value().numbers().novelty_smoothing, sample(0));
    }

    // @relation(CAT-CANCELLER-DESIGN-006, scope=function)
    TYPED_TEST(canceller_design_formats, ATableIsCheckedAsMakesResultIs) {
        using sample = TypeParam;
        using design = catenae::canceller_design<sample, 1, 1, 256>;
        constexpr catenae::canceller_numbers<sample> good{
            sample(0.9998), sample(0.9), sample(10), sample(1), sample(1e-12), sample(0),   sample(0),
            sample(0),      sample(0.8), 187u,       true,      true,          sample(0.9), 20u,
            sample(16),     sample(0.5), 24u,        375u,      sample(0.999), sample(2),   56u};
        constexpr design constant = design::from_table(good);
        static_assert(constant.numbers().narrowband_hold == 187u, "a table that is a design's makes a constant");
        const auto made_one = made(spec<sample>::echo(sample(48000)).with_narrowband_guard(sample(0.8)));
        ASSERT_TRUE(made_one.has_value());
        EXPECT_TRUE(same_numbers(made_one->numbers(), constant.numbers()))
            << "from_spec() at the calibration is this table";
        const auto rejects = [](const catenae::canceller_numbers<sample>& n) {
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design::from_table(n)));
        };
        auto n       = good;
        n.transition = std::numeric_limits<sample>::quiet_NaN();
        rejects(n);
        n            = good;
        n.transition = sample(0);
        rejects(n);
        n                 = good;
        n.noise_smoothing = sample(1);
        rejects(n);
        n                 = good;
        n.narrowband_hold = 0;
        rejects(n);
        n             = good;
        n.rescue_hold = 0;
        rejects(n);
        // Two references take the same numbers, the guard and the discount with them.
        using two                  = catenae::canceller_design<sample, 2, 1, 256>;
        constexpr two constant_two = two::from_table(good);
        EXPECT_TRUE(same_numbers(constant_two.numbers(), constant.numbers()));
    }

    // @relation(CAT-CANCELLER-DESIGN-017, scope=function)
    TYPED_TEST(canceller_design_formats, TheCoupledCoreTakesTheKalmanCoresNumbers) {
        using sample  = TypeParam;
        using kalman  = catenae::canceller_design<sample, 2, 1, 256>;
        using coupled = catenae::canceller_design<sample, 2, 1, 256, catenae::coupled_kalman>;
        static_assert(std::is_same<typename coupled::spec_type, typename kalman::spec_type>::value,
                      "the coupled core's spec is the Kalman core's");
        static_assert(std::is_same<typename coupled::numbers_type, typename kalman::numbers_type>::value,
                      "and its numbers");
        using spec_two = catenae::canceller_spec<sample, 2, 1>;
        for (const auto& s :
             {spec_two::echo(sample(16000)), spec_two::echo(sample(48000)), spec_two::feedback(sample(48000), 256)}) {
            const auto k = kalman::from_spec(s);
            const auto c = coupled::from_spec(s);
            ASSERT_TRUE(k.has_value());
            ASSERT_TRUE(c.has_value());
            EXPECT_TRUE(same_numbers(c->numbers(), k->numbers()));
            EXPECT_TRUE(same_numbers(coupled::from_table(k->numbers()).numbers(), k->numbers()));
            auto broken       = k->numbers();
            broken.transition = sample(0);
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(coupled::from_table(broken)));
        }
    }

    // ------------------------------------------------------------------------------ the NLMS core

    template <typename S>
    using nlms_spec = catenae::canceller_spec<S, 1, 1, catenae::nlms>;

    template <typename S, std::size_t Hop>
    using nlms_design = catenae::canceller_design<S, 1, 1, Hop, catenae::nlms>;


    /// Whether the NLMS spec `s` is refused at hop 256, and with what.
    template <typename S>
    bool nlms_refused_with(const nlms_spec<S>& s, status why) {
        const auto d = nlms_design<S, 256>::from_spec(s);
        return !d.has_value() && d.error() == why;
    }


    /// The NLMS numbers from_spec() gives `s` at a hop of 64 to 1024.
    template <typename S>
    catenae::canceller_numbers<S, catenae::nlms> nlms_numbers_at(std::size_t hop, const nlms_spec<S>& s) {
        switch (hop) {
        case 64:
            return nlms_design<S, 64>::from_spec(s)->numbers();
        case 128:
            return nlms_design<S, 128>::from_spec(s)->numbers();
        case 256:
            return nlms_design<S, 256>::from_spec(s)->numbers();
        case 512:
            return nlms_design<S, 512>::from_spec(s)->numbers();
        default:
            return nlms_design<S, 1024>::from_spec(s)->numbers();
        }
    }


    /// `f` raised to the ratio of the hop in seconds to the calibration hop, the ratio in S as the
    /// designer computes it and the power in double, rounded to S.
    template <typename S>
    S raised(S f, std::size_t hop, const nlms_spec<S>& s) {
        const S seconds = static_cast<S>(hop) / s.sample_rate;
        const S ratio   = seconds / s.calibration_hop;
        return static_cast<S>(std::pow(static_cast<double>(f), at_run_time(static_cast<double>(ratio))));
    }

    // MuTap's partitioned_fdaf::config at its defaults (fdaf.h at c6ce7a7).
    // @relation(CAT-CANCELLER-DESIGN-008, scope=function)
    TYPED_TEST(canceller_design_formats, NlmsDefaultsAreMutaps) {
        using sample     = TypeParam;
        constexpr auto d = nlms_spec<sample>::defaults(sample(48000));
        EXPECT_EQ(d.sample_rate, sample(48000));
        EXPECT_EQ(d.calibration_hop, sample(256) / sample(48000));
        EXPECT_TRUE(d.adapt);
        EXPECT_TRUE(d.constrained);
        EXPECT_EQ(d.step_size, sample(0.5));
        EXPECT_EQ(d.regularization, sample(1e-12));
        EXPECT_EQ(d.power_smoothing, sample(0));
        EXPECT_EQ(d.relative_regularization, sample(1e-2));
        EXPECT_EQ(d.ipc_smoothing, sample(0.95));
        EXPECT_FALSE(d.ipc_step_scaling);
        EXPECT_EQ(d.ipc_freeze_threshold, sample(0));
        EXPECT_EQ(d.transient_freeze_ratio, sample(0));
    }

    // The two smoothings are raised to the ratio of the hops and nothing else moves; at the
    // calibration hop nothing does. In double each is pow over the ratio; in float within 1 unit in
    // the last place of it, the maths library's powf over the designer's own inputs.
    // @relation(CAT-CANCELLER-DESIGN-009, CAT-CANCELLER-DESIGN-007, scope=function)
    TYPED_TEST(canceller_design_formats, NlmsSmoothingsAreRescaledToTheBlock) {
        using sample            = TypeParam;
        constexpr bool exact    = std::is_same<sample, double>::value;
        const auto     at_48000 = nlms_design<sample, 256>::from_spec(
            nlms_spec<sample>::defaults(sample(48000)).with_power_smoothing(sample(0.9)).with_ipc_step_scaling(true));
        ASSERT_TRUE(at_48000.has_value());
        const auto& c = at_48000->numbers();
        EXPECT_EQ(c.power_smoothing, sample(0.9));
        EXPECT_EQ(c.ipc_smoothing, sample(0.95));
        EXPECT_EQ(c.step_size, sample(0.5));
        EXPECT_EQ(c.regularization, sample(1e-12));
        EXPECT_EQ(c.relative_regularization, sample(1e-2));
        EXPECT_TRUE(c.adapt && c.constrained && c.ipc_step_scaling);
        const double      rates[] = {8000.0, 16000.0, 22050.0, 24000.0, 32000.0, 44100.0, 48000.0, 96000.0};
        const std::size_t hops[]  = {64, 128, 256, 512, 1024};
        long              worst   = 0;
        for (const double rate : rates) {
            for (const std::size_t hop : hops) {
                const auto s = nlms_spec<sample>::defaults(static_cast<sample>(rate))
                                   .with_power_smoothing(sample(0.9))
                                   .with_ipc_freeze_threshold(sample(0.1))
                                   .with_transient_freeze_ratio(sample(8));
                const auto n = nlms_numbers_at(hop, s);
                const long p = ulps(n.power_smoothing, raised(s.power_smoothing, hop, s));
                const long i = ulps(n.ipc_smoothing, raised(s.ipc_smoothing, hop, s));
                worst        = p > worst ? p : worst;
                worst        = i > worst ? i : worst;
                EXPECT_EQ(n.step_size, s.step_size) << rate << " Hz, hop " << hop;
                EXPECT_EQ(n.ipc_freeze_threshold, s.ipc_freeze_threshold) << rate << " Hz, hop " << hop;
                EXPECT_EQ(n.transient_freeze_ratio, s.transient_freeze_ratio) << rate << " Hz, hop " << hop;
            }
        }
        std::printf("[ canceller design ] %s: the NLMS smoothings %ld ulps from pow over their inputs at worst\n",
                    exact ? "double" : "float", worst);
        EXPECT_LE(worst, exact ? 0 : 1);
    }

    // @relation(CAT-CANCELLER-DESIGN-003, scope=function)
    TYPED_TEST(canceller_design_formats, NlmsNonFiniteNumberOrNoRateIsInvalid) {
        using sample     = TypeParam;
        const sample nan = std::numeric_limits<sample>::quiet_NaN();
        const sample inf = std::numeric_limits<sample>::infinity();
        const auto   d   = nlms_spec<sample>::defaults(sample(48000));
        EXPECT_TRUE(nlms_refused_with(d.with_step_size(nan), status::invalid_argument));
        EXPECT_TRUE(nlms_refused_with(d.with_relative_regularization(inf), status::invalid_argument));
        EXPECT_TRUE(nlms_refused_with(d.with_ipc_smoothing(nan), status::invalid_argument));
        EXPECT_TRUE(nlms_refused_with(d.with_transient_freeze_ratio(inf), status::invalid_argument));
        EXPECT_TRUE(nlms_refused_with(d.with_sample_rate(sample(0)), status::invalid_argument));
        EXPECT_TRUE(nlms_refused_with(d.with_calibration_hop(sample(-1)), status::invalid_argument));
        EXPECT_TRUE((nlms_design<sample, 256>::from_spec(d).has_value()));
    }

    // MuTap's FdafConfigValidation.RejectsBadConfigs and AdaptationControlConfigValidation's, each
    // a status (its hop of 100 and its partitions of 0 are the stage's static assertions).
    // @relation(CAT-CANCELLER-DESIGN-004, scope=function)
    TYPED_TEST(canceller_design_formats, NlmsOutsideMutapsDomainsIsOutOfRange) {
        using sample = TypeParam;
        const auto d = nlms_spec<sample>::defaults(sample(48000));
        EXPECT_TRUE(nlms_refused_with(d.with_step_size(sample(0)), status::out_of_range));
        EXPECT_TRUE(nlms_refused_with(d.with_step_size(sample(2)), status::out_of_range));
        EXPECT_TRUE(nlms_refused_with(d.with_regularization(sample(0)), status::out_of_range));
        EXPECT_TRUE(nlms_refused_with(d.with_power_smoothing(sample(1)), status::out_of_range));
        EXPECT_TRUE(nlms_refused_with(d.with_power_smoothing(sample(-0.5)), status::out_of_range));
        EXPECT_TRUE(nlms_refused_with(d.with_relative_regularization(sample(-1)), status::out_of_range));
        EXPECT_TRUE(nlms_refused_with(d.with_ipc_smoothing(sample(1)), status::out_of_range));
        EXPECT_TRUE(nlms_refused_with(d.with_ipc_freeze_threshold(sample(1.5)), status::out_of_range));
        EXPECT_TRUE(nlms_refused_with(d.with_transient_freeze_ratio(sample(-1)), status::out_of_range));
        EXPECT_TRUE((nlms_design<sample, 256>::from_spec(d.with_ipc_freeze_threshold(sample(1))).has_value()));
    }

    // @relation(CAT-CANCELLER-DESIGN-006, scope=function)
    TYPED_TEST(canceller_design_formats, AnNlmsTableIsCheckedAsMakesResultIs) {
        using sample = TypeParam;
        using design = nlms_design<sample, 256>;
        constexpr catenae::canceller_numbers<sample, catenae::nlms> good{
            true, true, sample(0.5), sample(1e-12), sample(0), sample(1e-2), sample(0.95), false, sample(0), sample(0)};
        constexpr design constant = design::from_table(good);
        static_assert(constant.numbers().step_size > sample(0), "a table that is a design's makes a constant");
        const auto made_one = design::from_spec(nlms_spec<sample>::defaults(sample(48000)));
        ASSERT_TRUE(made_one.has_value());
        const auto& m    = made_one->numbers();
        const auto  bits = [](sample x, sample y) { return std::memcmp(&x, &y, sizeof x) == 0; };
        EXPECT_TRUE(m.adapt == good.adapt && m.constrained == good.constrained && bits(m.step_size, good.step_size)
                    && bits(m.regularization, good.regularization) && bits(m.power_smoothing, good.power_smoothing)
                    && bits(m.relative_regularization, good.relative_regularization)
                    && bits(m.ipc_smoothing, good.ipc_smoothing) && m.ipc_step_scaling == good.ipc_step_scaling
                    && bits(m.ipc_freeze_threshold, good.ipc_freeze_threshold)
                    && bits(m.transient_freeze_ratio, good.transient_freeze_ratio))
            << "from_spec() at the calibration is this table";
        const auto rejects = [](const catenae::canceller_numbers<sample, catenae::nlms>& n) {
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design::from_table(n)));
        };
        auto n      = good;
        n.step_size = std::numeric_limits<sample>::quiet_NaN();
        rejects(n);
        n           = good;
        n.step_size = sample(2);
        rejects(n);
        n                = good;
        n.regularization = sample(0);
        rejects(n);
        n               = good;
        n.ipc_smoothing = sample(1);
        rejects(n);
        n                        = good;
        n.transient_freeze_ratio = sample(-1);
        rejects(n);
    }

} // namespace
