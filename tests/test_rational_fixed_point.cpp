/// @file test_rational_fixed_point.cpp
/// @brief rational's fixed-point profiles as numbers, every ratio at every profile: the rows'
/// exact sums, what a dot multiplies, each format's floor under double, the stopband a
/// quantized table attains, and the floor a chain stacks.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_fixed_point.cpp at 4496888 (NOTICE.md), with
// its pins: FixedPoint.EveryRowSumsToExactUnityInBothFormats,
// Q15DecimatorTableIsTheInterpolatorsTable, StructuralZerosNeverEnterTheDot,
// Q31TracksDoubleAndQ15IsTheFormatFloor, QuantizedTablesAttainTheirStatedStopbands,
// RelaxedQ15TablesStopbandsAreStated, FourthBandRelaxedQ15TablesStopbandsAreStated,
// TheTransparentTiersNewRelaxedQ15TablesStopbandsAreStated and ChainsStackTheFloorStageByStage.
// The fingerprints (tests/test_rational_reference.h) hold catenae's fixed-point outputs to
// SampleRateTap's on one input; these are the properties that make those outputs right, and the
// numbers a caller is owed: Q31 tracks double a decade under float, Q15 is limited by its
// Q1.14 taps, and its limits are stated a stage at a time.
//
// SampleRateTap's bit pins of the tables are not carried (the fingerprints stand for them), nor
// the rows at the divisor 147/160, which only a chain through bridge runs.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/profile.h"
#include "catenae/rational_chain.h"
#include "catenae/resample.h"
#include "test_rational_quality.h"

namespace {

    namespace q = catenae_test::rational_quality;

    template <std::size_t L, std::size_t M>
    using r = catenae::ratio_t<L, M>;

    /// SampleRateTap's pins of one ratio at the four profiles, super_economy first: what an
    /// output's dots multiply over a superblock in float and Q31 (the design's nonzero taps)
    /// and in Q15 at transparent, where the outer taps fall under half a Q1.14 step and are
    /// trimmed (at the 70 dB profiles Q15's count is float's); the worst stopband the Q15 table
    /// attains on the 16384-point grid, in dB; and Q15's RMS departure from double on the
    /// reference noise, in dBFS.
    struct ratio_pins {
        std::size_t                up;
        std::size_t                down;
        std::array<std::size_t, 4> macs;
        std::size_t                q15_macs_transparent;
        std::array<double, 4>      q15_stop_db;
        std::array<double, 4>      q15_rms_dbfs;
    };

    // Measured by SampleRateTap 2026-11-20 and 2026-11-21 (GCC 13, x86-64; the formats are exact
    // integer arithmetic, so every host and target computes the same bits).
    constexpr std::array<ratio_pins, 16> pins = {{
        {2, 1, {17, 21, 25, 51}, 43, {-71.4, -70.6, -70.7, -77.1}, {-94.6, -95.3, -94.2, -92.0}},
        {1, 2, {17, 21, 25, 51}, 43, {-71.4, -70.6, -70.7, -77.1}, {-96.0, -97.2, -95.5, -94.4}},
        {3, 1, {33, 41, 49, 101}, 87, {-72.7, -71.8, -71.8, -74.2}, {-94.5, -95.4, -92.7, -90.5}},
        {1, 3, {33, 41, 49, 101}, 87, {-72.7, -71.8, -71.8, -74.2}, {-97.4, -97.7, -96.2, -95.6}},
        {4, 1, {49, 61, 73, 151}, 131, {-72.8, -73.9, -70.4, -78.1}, {-94.9, -93.5, -92.5, -90.7}},
        {1, 4, {49, 61, 73, 151}, 131, {-72.8, -73.9, -70.4, -78.1}, {-98.7, -97.0, -96.7, -96.3}},
        {6, 1, {71, 101, 121, 251}, 215, {-71.9, -71.8, -71.0, -77.8}, {-93.6, -93.5, -92.7, -90.8}},
        {1, 6, {71, 101, 121, 251}, 215, {-71.9, -71.8, -71.0, -77.8}, {-98.6, -98.6, -97.7, -97.5}},
        {8, 1, {99, 141, 169, 351}, 299, {-72.4, -72.9, -73.6, -77.9}, {-93.8, -92.6, -91.9, -90.0}},
        {1, 8, {99, 141, 169, 351}, 299, {-72.4, -72.9, -73.6, -77.9}, {-99.4, -99.4, -98.8, -100.5}},
        {3, 2, {33, 41, 49, 101}, 87, {-72.7, -71.8, -71.8, -74.2}, {-94.4, -95.5, -92.9, -90.5}},
        {2, 3, {47, 59, 71, 149}, 131, {-73.5, -73.6, -71.9, -79.1}, {-96.8, -96.3, -95.1, -94.4}},
        {4, 3, {49, 61, 73, 151}, 131, {-72.8, -73.9, -70.4, -78.1}, {-95.2, -93.3, -92.6, -91.0}},
        {3, 4, {63, 79, 95, 199}, 171, {-73.8, -73.3, -73.7, -80.7}, {-97.2, -96.5, -95.4, -94.6}},
        {8, 3, {99, 141, 169, 351}, 299, {-72.4, -72.9, -73.6, -77.9}, {-93.7, -92.3, -91.8, -90.1}},
        {3, 8, {111, 159, 191, 399}, 349, {-71.9, -73.4, -71.8, -81.5}, {-98.8, -97.4, -97.9, -95.5}},
    }};

    /// A ratio's pins.
    template <typename Ratio>
    const ratio_pins& pins_of() noexcept {
        for (const ratio_pins& p : pins) {
            if (p.up == Ratio::up && p.down == Ratio::down) {
                return p;
            }
        }
        return pins[0];
    }

    /// The rows of a stage's table: L phases, or a decimator's M branches.
    template <typename Ratio>
    constexpr std::size_t rows_of = Ratio::up == 1 ? Ratio::down : Ratio::up;

    /// A format's coefficient unity: Q1.14 in Q15, Q1.30 in Q31 and Q4.27.
    template <typename S>
    constexpr std::int64_t unity = std::is_same<S, catenae::q15>::value ? std::int64_t{1} << 14 : std::int64_t{1} << 30;

    /// "3/2 at economy in 16-bit words", for a failure's message.
    template <typename S, typename Ratio, typename Profile>
    std::string where() {
        return std::to_string(Ratio::up) + "/" + std::to_string(Ratio::down) + " at "
               + q::profile_names[q::profile_index<Profile>()] + " in "
               + std::to_string(8 * sizeof(catenae::storage_t<S>)) + "-bit words";
    }

    // ---- The rows' sums ----------------------------------------------------------------------

    /// Every phase row of an interpolator or a mixed ratio sums to the format's unity times the
    /// stage's gain (a Q15 mixed ratio going down's power of two); a decimator's whole filter to
    /// unity times its gain, and in Q15, whose gain is M, each branch to unity.
    template <typename Stage, typename S, typename Ratio>
    void rows_sum_to_their_gain(const std::string& what) {
        const auto   gain  = static_cast<std::int64_t>(Stage::table_gain());
        std::int64_t whole = 0;
        for (std::size_t row = 0; row < rows_of<Ratio>; ++row) {
            std::int64_t sum = 0;
            for (std::size_t t = 0; t < Stage::row_length(); ++t) {
                sum += Stage::coefficient(row, t);
            }
            whole += sum;
            if constexpr (Ratio::up != 1) {
                EXPECT_EQ(sum, unity<S> * gain) << what << ", row " << row;
            }
            else if constexpr (std::is_same<S, catenae::q15>::value) {
                EXPECT_EQ(sum, unity<S>) << what << ", branch " << row;
            }
        }
        if constexpr (Ratio::up == 1) {
            EXPECT_EQ(whole, unity<S> * gain) << what << ", the whole filter";
        }
    }

    template <typename S, typename Ratio, typename Profile, std::uint32_t Divisor = 1>
    void rows_sum_at() {
        rows_sum_to_their_gain<catenae::rational<S, 1, Ratio, Profile, Divisor>, S, Ratio>(
            where<S, Ratio, Profile>() + ", divisor " + std::to_string(Divisor));
    }

    template <typename T>
    class rational_fixed_point : public ::testing::Test {};

    using q15_and_q31 = ::testing::Types<catenae::q15, catenae::q31>;
    TYPED_TEST_SUITE(rational_fixed_point, q15_and_q31, );

    // Verifies CAT-RESAMPLE-002.
    TYPED_TEST(rational_fixed_point, EveryRowSumsToItsGainExactly) {
        q::for_each_profile([]([[maybe_unused]] auto p) {
            using profile = typename decltype(p)::type;
            q::for_each_ratio(
                []([[maybe_unused]] auto ratio) { rows_sum_at<TypeParam, typename decltype(ratio)::type, profile>(); });
            // The 4th-band stage at every other design divisor the coverage matrix runs it at.
            rows_sum_at<TypeParam, r<4, 1>, profile, 2>();
            rows_sum_at<TypeParam, r<1, 4>, profile, 2>();
            rows_sum_at<TypeParam, r<4, 1>, profile, 3>();
            rows_sum_at<TypeParam, r<1, 4>, profile, 3>();
            rows_sum_at<TypeParam, r<4, 1>, profile, 4>();
            rows_sum_at<TypeParam, r<1, 4>, profile, 4>();
            rows_sum_at<TypeParam, r<4, 1>, profile, 6>();
            rows_sum_at<TypeParam, r<1, 4>, profile, 6>();
            rows_sum_at<TypeParam, r<4, 1>, profile, 8>();
            rows_sum_at<TypeParam, r<1, 4>, profile, 8>();
            rows_sum_at<TypeParam, r<4, 1>, profile, 12>();
            rows_sum_at<TypeParam, r<1, 4>, profile, 12>();
        });
        // And the designs only the 120 dB tier's chains run: by 6 and by 8 at divisor 2.
        rows_sum_at<TypeParam, r<6, 1>, catenae::transparent, 2>();
        rows_sum_at<TypeParam, r<1, 6>, catenae::transparent, 2>();
        rows_sum_at<TypeParam, r<8, 1>, catenae::transparent, 2>();
        rows_sum_at<TypeParam, r<1, 8>, catenae::transparent, 2>();
    }

    /// A Q15 decimator's table is its band's Q15 interpolator's: each of its M branches is the
    /// design's branch quantized at unity, as each phase of the interpolator is, the 1 / M in
    /// the one rounding. So the two attain the same stopband.
    template <std::size_t Band, typename Profile>
    void q15_tables_are_shared() {
        using up   = catenae::rational<catenae::q15, 1, r<Band, 1>, Profile>;
        using down = catenae::rational<catenae::q15, 1, r<1, Band>, Profile>;
        ASSERT_EQ(up::row_length(), down::row_length());
        for (std::size_t row = 0; row < Band; ++row) {
            for (std::size_t t = 0; t < up::row_length(); ++t) {
                ASSERT_EQ(up::coefficient(row, t), down::coefficient(row, t))
                    << "by " << Band << " at " << q::profile_names[q::profile_index<Profile>()] << ", row " << row
                    << " tap " << t;
            }
        }
    }

    // Verifies CAT-RESAMPLE-002.
    TEST(rational_fixed_point_tables, AQ15DecimatorsTableIsItsInterpolators) {
        q::for_each_profile([]([[maybe_unused]] auto p) {
            using profile = typename decltype(p)::type;
            q15_tables_are_shared<2, profile>();
            q15_tables_are_shared<3, profile>();
            q15_tables_are_shared<4, profile>();
            q15_tables_are_shared<6, profile>();
            q15_tables_are_shared<8, profile>();
        });
        static_assert(catenae::down6<catenae::q15, 1>::table_gain() == 6, "a Q15 decimator's gain is M");
        static_assert(catenae::down6<catenae::q31, 1>::table_gain() == 1, "Q31 holds h / M");
        static_assert(catenae::up6<catenae::q15, 1>::table_gain() == 1, "an interpolator's rows are at unity");
        static_assert(catenae::down4<catenae::q15, 1>::table_gain() == 4, "a Q15 decimator's gain is M");
    }

    // ---- What a dot multiplies ---------------------------------------------------------------

    /// Whether a coefficient is zero, in any format, without comparing a float for equality.
    template <typename C>
    bool is_zero(C c) noexcept {
        return !(c < C{0}) && !(c > C{0});
    }

    /// What one stage's dots multiply over a superblock, counted from its rows: each row's span
    /// from its first nonzero tap to its last, and the taps inside those spans that the design
    /// (the double stage's row) holds at zero.
    struct dot_count {
        std::size_t spans; ///< the spans' lengths, summed
        std::size_t zeros; ///< the design's zeros inside them
    };

    template <typename S, typename Ratio, typename Profile>
    dot_count count_the_dots() {
        using stage  = catenae::rational<S, 1, Ratio, Profile>;
        using design = catenae::rational<double, 1, Ratio, Profile>;
        dot_count got{0, 0};
        EXPECT_EQ(stage::row_length(), design::row_length());
        for (std::size_t row = 0; row < rows_of<Ratio>; ++row) {
            std::size_t first = stage::row_length();
            std::size_t last  = 0;
            for (std::size_t t = 0; t < stage::row_length(); ++t) {
                if (!is_zero(stage::coefficient(row, t))) {
                    first = std::min(first, t);
                    last  = t;
                }
            }
            if (first == stage::row_length()) {
                continue;
            }
            got.spans += last - first + 1;
            for (std::size_t t = first; t <= last; ++t) {
                got.zeros += is_zero(design::coefficient(row, t)) ? 1u : 0u;
            }
        }
        EXPECT_EQ(got.spans, stage::macs_per_superblock()) << where<S, Ratio, Profile>();
        return got;
    }

    // The structural zeros never enter the dot of an interpolator, a decimator or a mixed ratio
    // going up: every stored row is trimmed to its nonzero span and no design zero lies inside
    // it. A mixed ratio going down (2/3, 3/4, 3/8) runs the L-phase machine over a band-M design,
    // so each of its L rows crosses every M-th of the band's zeros: those it multiplies, and the
    // count is printed.
    //
    // Verifies CAT-RESAMPLE-002.
    TEST(rational_fixed_point_tables, TheDotsAreTheRowsNonzeroSpans) {
        q::for_each_profile([]([[maybe_unused]] auto p) {
            using profile = typename decltype(p)::type;
            q::for_each_ratio([]([[maybe_unused]] auto tagged) {
                using ratio             = typename decltype(tagged)::type;
                const std::size_t at    = q::profile_index<profile>();
                const ratio_pins& pin   = pins_of<ratio>();
                const std::size_t q15   = at == 3 ? pin.q15_macs_transparent : pin.macs[at];
                const dot_count   f     = count_the_dots<float, ratio, profile>();
                const dot_count   w31   = count_the_dots<catenae::q31, ratio, profile>();
                const dot_count   w15   = count_the_dots<catenae::q15, ratio, profile>();
                const std::string label = where<float, ratio, profile>();
                EXPECT_EQ(f.spans, pin.macs[at]) << label;
                EXPECT_EQ(w31.spans, pin.macs[at]) << label << ": Q31 keeps every nonzero tap";
                EXPECT_EQ(w15.spans, q15) << label << ": Q15's quantized span";
                EXPECT_EQ(w31.zeros, f.zeros) << label;
                constexpr bool mixed_down = ratio::up != 1 && ratio::down > ratio::up;
                if constexpr (!mixed_down) {
                    EXPECT_EQ(f.zeros + w15.zeros, 0u) << label << ": a structural zero inside a dot";
                }
                else {
                    std::printf("[ measured ] %u/%u at %s: %u of %u multiplies a superblock meet a structural zero\n",
                                q::printable(ratio::up), q::printable(ratio::down), q::profile_names[at],
                                q::printable(f.zeros), q::printable(pin.macs[at]));
                }
            });
        });
    }

    // ---- Each format's floor under double ----------------------------------------------------

    /// The worst departures from the double stage over every ratio and profile.
    struct floors {
        double worst_float   = 0.0;    ///< |float - double|, full-scale units
        double worst_q31     = 0.0;    ///< |Q31 - double|
        double worst_q4_27   = 0.0;    ///< |Q4.27's words - double|: Q31's
        double worst_q15     = 0.0;    ///< |Q15 - double|
        double worst_rms_q15 = -400.0; ///< Q15's RMS departure, dBFS
    };

    /// One stage's departure from double on the reference noise, sample by sample.
    struct departure {
        double worst;  ///< the largest
        double rms_db; ///< the RMS, in dB re full scale
    };

    template <typename S, typename Ratio, typename Profile>
    departure departure_of(const std::vector<double>& x, const std::vector<double>& d) {
        const std::vector<double> y = q::run_units<catenae::rational<S, 1, Ratio, Profile>>(x);
        departure                 got{0.0, -400.0};
        EXPECT_EQ(y.size(), d.size());
        double energy = 0.0;
        for (std::size_t i = 0; i < std::min(y.size(), d.size()); ++i) {
            got.worst = std::max(got.worst, std::fabs(y[i] - d[i]));
            energy += (y[i] - d[i]) * (y[i] - d[i]);
        }
        got.rms_db = 10.0 * std::log10(energy / static_cast<double>(d.size()) + 1e-300);
        return got;
    }

    // Cross-precision on the reference noise (480 frames, peak 0.9), every stage against double.
    // SampleRateTap measured worst |Q31 - double| 2.5e-9 (3/4 at transparent) and Q15's RMS
    // departure -90.0 to -100.5 dBFS by stage, its worst sample 1.38e-4; its float, summed in
    // double, 5.7e-8. catenae's float sums in float (D36), so its floor is its own and is
    // FloatFollowsDoubleWithinItsFloor's below.
    //
    // Verifies CAT-RESAMPLE-001.
    TEST(rational_fixed_point_floors, Q31TracksDoubleAndQ15IsTheFormatsFloor) {
        const std::vector<double> x = q::reference_noise();
        floors                    all;
        q::for_each_profile([&]([[maybe_unused]] auto p) {
            using profile = typename decltype(p)::type;
            q::for_each_ratio([&]([[maybe_unused]] auto tagged) {
                using ratio                     = typename decltype(tagged)::type;
                const std::size_t         at    = q::profile_index<profile>();
                const std::vector<double> d     = q::run_units<catenae::rational<double, 1, ratio, profile>>(x);
                const departure           w31   = departure_of<catenae::q31, ratio, profile>(x, d);
                const departure           w27   = departure_of<catenae::q4_27, ratio, profile>(x, d);
                const departure           w15   = departure_of<catenae::q15, ratio, profile>(x, d);
                const std::string         label = where<double, ratio, profile>();
                EXPECT_LT(w31.worst, 5e-9) << label << ": Q31 against double";
                EXPECT_LT(w27.worst, 5e-9) << label << ": Q4.27's words against double";
                EXPECT_LT(w15.worst, 2.5e-4) << label << ": Q15 against double";
                EXPECT_NEAR(w15.rms_db, pins_of<ratio>().q15_rms_dbfs[at], 1.0) << label << ": Q15's RMS floor";
                all.worst_q31     = std::max(all.worst_q31, w31.worst);
                all.worst_q4_27   = std::max(all.worst_q4_27, w27.worst);
                all.worst_q15     = std::max(all.worst_q15, w15.worst);
                all.worst_rms_q15 = std::max(all.worst_rms_q15, w15.rms_db);
            });
        });
        std::printf("[ measured ] sixteen ratios at four profiles on the reference noise: worst |Q31 - double| %.2e, "
                    "|Q4.27 - double| %.2e, |Q15 - double| %.2e, Q15's RMS at most %.1f dBFS\n",
                    all.worst_q31, all.worst_q4_27, all.worst_q15, all.worst_rms_q15);
        EXPECT_LT(all.worst_q31 * 10.0, 6e-8) << "Q31 a decade under SampleRateTap's float floor";
    }

    // DISABLED: it does not pass, and is kept as the finding it is. SampleRateTap's bound for its
    // float is 6e-8 (FixedPoint.Q31TracksDoubleAndQ15IsTheFormatFloor, measured 5.7e-8, by 8 at
    // transparent): its float stage sums in double and rounds once (DspTap's sample_traits<float>,
    // accum = double). catenae's float sums in float, four partial sums (D36, the card's Sum row),
    // and measures 1.09e-7 at worst (4/1 and 4/3 at transparent; GCC 13, x86-64, Release,
    // contraction off), 32 of the 64 stages past 6e-8: 4 of 16 at super_economy, 9 at economy, 9
    // at balanced, 10 at transparent. The float floor catenae states is its own, a stage at a time
    // against the block's peak (tests/test_rational_reference.h, CAT-RESAMPLE-005).
    //
    // Verifies CAT-RESAMPLE-001.
    TEST(rational_fixed_point_floors, DISABLED_FloatFollowsDoubleWithinSampleRateTapsFloor) {
        const std::vector<double> x             = q::reference_noise();
        double                    worst         = 0.0;
        const char*               worst_profile = "";
        std::size_t               worst_up      = 0;
        std::size_t               worst_down    = 0;
        q::for_each_profile([&]([[maybe_unused]] auto p) {
            using profile = typename decltype(p)::type;
            q::for_each_ratio([&]([[maybe_unused]] auto tagged) {
                using ratio                 = typename decltype(tagged)::type;
                const std::vector<double> d = q::run_units<catenae::rational<double, 1, ratio, profile>>(x);
                const departure           f = departure_of<float, ratio, profile>(x, d);
                EXPECT_LT(f.worst, 6e-8) << where<float, ratio, profile>() << ": float against double";
                if (f.worst > worst) {
                    worst         = f.worst;
                    worst_profile = q::profile_names[q::profile_index<profile>()];
                    worst_up      = ratio::up;
                    worst_down    = ratio::down;
                }
            });
        });
        std::printf("[ measured ] sixteen ratios at four profiles on the reference noise: worst |float - double| %.2e "
                    "(%u/%u at %s)\n",
                    worst, q::printable(worst_up), q::printable(worst_down), worst_profile);
    }

    // ---- A chain's floor ---------------------------------------------------------------------

    /// A chain in a fixed format against the double chain on the reference noise: the worst
    /// sample and the RMS, in full-scale units and dBFS.
    template <typename Fixed, typename Double>
    departure chain_floor() {
        using v                     = typename Fixed::input_port::value_type;
        const std::vector<double> x = q::reference_noise();
        std::vector<v>            words(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            words[i] = q::to_sample<v>(x[i]);
        }
        const std::vector<double> d = q::run_chain_words<Double>(x);
        const std::vector<v>      y = q::run_chain_words<Fixed>(words);
        departure                 got{0.0, -400.0};
        EXPECT_EQ(y.size(), d.size());
        double energy = 0.0;
        for (std::size_t i = 0; i < std::min(y.size(), d.size()); ++i) {
            const double diff = static_cast<double>(y[i]) / q::full_scale<v>() - d[i];
            got.worst         = std::max(got.worst, std::fabs(diff));
            energy += diff * diff;
        }
        got.rms_db = 10.0 * std::log10(energy / static_cast<double>(d.size()) + 1e-300);
        return got;
    }

    // Chains stack the floors stage by stage: Q15 and Q31 through named chains at economy against
    // the double chain on the reference noise.
    //
    // Verifies CAT-RATIONAL-CHAIN-007.
    TEST(rational_fixed_point_floors, ChainsStackTheFloorStageByStage) {
        using catenae::q15;
        using catenae::q31;
        const departure a = chain_floor<catenae::down4_down4_down3<q15, 1>, catenae::down4_down4_down3<double, 1>>();
        const departure b = chain_floor<catenae::up3_up4_up4<q15, 1>, catenae::up3_up4_up4<double, 1>>();
        const departure c = chain_floor<catenae::down4_down2<q15, 1>, catenae::down4_down2<double, 1>>();
        const departure d = chain_floor<catenae::down4_down4_down3<q31, 1>, catenae::down4_down4_down3<double, 1>>();
        std::printf("[ measured ] Q15 chains at economy: 1/48 worst %.2e rms %.1f dBFS; 48/1 worst %.2e rms %.1f "
                    "dBFS; 1/8 worst %.2e rms %.1f dBFS; Q31 1/48 worst %.2e\n",
                    a.worst, a.rms_db, b.worst, b.rms_db, c.worst, c.rms_db, d.worst);
        EXPECT_LT(a.worst, 4e-4);
        EXPECT_LT(b.worst, 4e-4);
        EXPECT_LT(c.worst, 4e-4);
        EXPECT_LT(a.rms_db, -80.0);
        EXPECT_LT(b.rms_db, -80.0);
        EXPECT_LT(c.rms_db, -80.0);
        EXPECT_LT(d.worst, 1e-8);
    }

    // ---- The stopband a quantized table attains ----------------------------------------------

#if !defined(CATENAE_TEST_EMULATED)

    // Hosted only: some two hundred and fifty tables through a 16384-point transform. The tables
    // are integer constants of the types, the same on every target, and the measurement is
    // double arithmetic an emulated leg would spend minutes of soft float on; SampleRateTap
    // excludes these from its emulated legs by name.

    constexpr std::size_t grid_points = 16384; // the designer's grid (SampleRateTap's k_design_grid_points)

    /// The worst response of a stage's stored table from its stopband's edge to half the high
    /// rate, relative to its gain at DC, in dB: the prototype put back together from the rows
    /// (row r's storage tap t is design tap r + (T - 1 - t) rows), on the designer's grid. The
    /// edge is (1 - f_pass / divisor) / band of the high rate, f_pass the profile's.
    template <typename Stage, typename Ratio>
    double table_stopband_db(double passband) {
        constexpr std::size_t rows  = rows_of<Ratio>;
        constexpr std::size_t band  = Ratio::up > Ratio::down ? Ratio::up : Ratio::down;
        const std::size_t     t_len = Stage::row_length();
        std::vector<double>   h(t_len * rows, 0.0);
        double                dc = 0.0;
        for (std::size_t row = 0; row < rows; ++row) {
            for (std::size_t t = 0; t < t_len; ++t) {
                const double c                  = static_cast<double>(Stage::coefficient(row, t));
                h[row + (t_len - 1 - t) * rows] = c;
                dc += c;
            }
        }
        const double f0    = (1.0 - passband) / static_cast<double>(band);
        double       worst = 0.0;
        for (std::size_t g = 0; g < grid_points; ++g) {
            const double f = f0 + (0.5 - f0) * static_cast<double>(g) / static_cast<double>(grid_points - 1);
            const std::complex<double> w = std::polar(1.0, -2.0 * q::pi * f);
            std::complex<double>       acc{0.0, 0.0};
            for (std::size_t i = h.size(); i-- > 0;) {
                acc = acc * w + h[i];
            }
            worst = std::max(worst, std::abs(acc));
        }
        return 20.0 * std::log10(worst / dc + 1e-300);
    }

    template <typename S, typename Ratio, typename Profile, std::uint32_t Divisor = 1>
    double stopband_at() {
        const double passband = static_cast<double>(Profile::passband.up) / static_cast<double>(Profile::passband.down);
        return table_stopband_db<catenae::rational<S, 1, Ratio, Profile, Divisor>, Ratio>(
            passband / static_cast<double>(Divisor));
    }

    // Q31 keeps the design's stopband (SampleRateTap measured it within 0.1 dB of the design's,
    // which has 1 dB to spare); Q15's is the format's, pinned a stage at a time within 0.5 dB. A
    // decimator's Q15 table is its band's interpolator's, so it attains what the interpolator
    // does; the 120 dB promise is float's and Q31's.
    //
    // Verifies CAT-PROFILE-001.
    TEST(rational_fixed_point_stopbands, QuantizedTablesAttainTheirStatedStopbands) {
        q::for_each_profile([]([[maybe_unused]] auto p) {
            using profile    = typename decltype(p)::type;
            double worst_q15 = -400.0;
            double worst_q31 = -400.0;
            q::for_each_ratio([&]([[maybe_unused]] auto tagged) {
                using ratio            = typename decltype(tagged)::type;
                const std::size_t at   = q::profile_index<profile>();
                const double      w31  = stopband_at<catenae::q31, ratio, profile>();
                const double      w15  = stopband_at<catenae::q15, ratio, profile>();
                const auto        a_db = static_cast<double>(profile::attenuation_db);
                EXPECT_LE(w31, -(a_db + 0.9)) << where<catenae::q31, ratio, profile>() << ": Q31 keeps the stopband";
                EXPECT_NEAR(w15, pins_of<ratio>().q15_stop_db[at], 0.5)
                    << where<catenae::q15, ratio, profile>() << ": Q15's attained stopband";
                worst_q15 = std::max(worst_q15, w15);
                worst_q31 = std::max(worst_q31, w31);
            });
            std::printf("[ measured ] the sixteen tables at %s: worst stopband Q31 %.1f dB, Q15 %.1f dB\n",
                        q::profile_names[q::profile_index<profile>()], worst_q31, worst_q15);
        });
    }

    /// The Q15 interpolator of a band at a profile and a design divisor: the worst of the five
    /// bands, kept with the band it was at.
    struct worst_band {
        double      db   = -400.0;
        std::size_t band = 0;
    };

    template <typename Profile, std::uint32_t Divisor>
    void relaxed_q15_stopbands(worst_band& worst) {
        const std::array<double, 5>          bands = {stopband_at<catenae::q15, r<2, 1>, Profile, Divisor>(),
                                                      stopband_at<catenae::q15, r<3, 1>, Profile, Divisor>(),
                                                      stopband_at<catenae::q15, r<4, 1>, Profile, Divisor>(),
                                                      stopband_at<catenae::q15, r<6, 1>, Profile, Divisor>(),
                                                      stopband_at<catenae::q15, r<8, 1>, Profile, Divisor>()};
        constexpr std::array<std::size_t, 5> names = {2, 3, 4, 6, 8};
        std::printf("[ measured ] Q15 at %s, divisor %s: up 2 %.1f, up 3 %.1f, up 4 %.1f, up 6 %.1f, up 8 %.1f dB\n",
                    q::profile_names[q::profile_index<Profile>()], std::to_string(Divisor).c_str(), bands[0], bands[1],
                    bands[2], bands[3], bands[4]);
        for (std::size_t b = 0; b < bands.size(); ++b) {
            if (bands[b] > worst.db) {
                worst.db   = bands[b];
                worst.band = names[b];
            }
        }
    }

    /// The worst Q15 table of a profile over the divisors 2 to 12 within a family.
    template <typename Profile>
    worst_band worst_relaxed_q15() {
        worst_band worst;
        relaxed_q15_stopbands<Profile, 2>(worst);
        relaxed_q15_stopbands<Profile, 3>(worst);
        relaxed_q15_stopbands<Profile, 4>(worst);
        relaxed_q15_stopbands<Profile, 6>(worst);
        relaxed_q15_stopbands<Profile, 8>(worst);
        relaxed_q15_stopbands<Profile, 12>(worst);
        std::printf("[ measured ] Q15 at %s, divisors 2 to 12: worst %.1f dB (up %u)\n",
                    q::profile_names[q::profile_index<Profile>()], worst.db, q::printable(worst.band));
        return worst;
    }

    // The stages a chain runs are designed at their design divisor, and those tables are not the
    // sixteen above. Every band's Q15 interpolator at every other divisor within a family (a
    // decimator's table is the same table, a mixed ratio's rows the same coefficients at a
    // power-of-two gain). SampleRateTap states the worst a profile: -70.5 dB at super_economy
    // and -70.4 dB at economy, both at divisors within a family, pinned here within 0.5 dB; at
    // balanced and transparent its worst, -70.1 and -72.7 dB, is at the divisor 147/160, which
    // is a chain through bridge's, so within a family they are bounds. At the 70 dB profiles
    // every one attains the tier.
    //
    // Verifies CAT-PROFILE-001.
    TEST(rational_fixed_point_stopbands, RelaxedQ15TablesAttainTheSeventyDecibelTier) {
        const worst_band se  = worst_relaxed_q15<catenae::super_economy>();
        const worst_band eco = worst_relaxed_q15<catenae::economy>();
        const worst_band bal = worst_relaxed_q15<catenae::balanced>();
        const worst_band tra = worst_relaxed_q15<catenae::transparent>();
        EXPECT_NEAR(se.db, -70.5, 0.5);
        EXPECT_NEAR(eco.db, -70.4, 0.5);
        EXPECT_LE(bal.db, -70.1 + 0.5);
        EXPECT_LE(tra.db, -72.7 + 0.5);
        EXPECT_LE(se.db, -70.0) << "every relaxed Q15 design attains the 70 dB tier";
        EXPECT_LE(eco.db, -70.0) << "every relaxed Q15 design attains the 70 dB tier";
        EXPECT_LE(bal.db, -70.0) << "every relaxed Q15 design attains the 70 dB tier";
    }

    /// The 4th-band stage at one profile and divisor: its Q15 table attains `stated` within
    /// 0.5 dB, the decimator's what the interpolator's does, and Q31 keeps the stopband.
    template <typename Profile, std::uint32_t Divisor>
    void fourth_band_at(double stated) {
        const double up   = stopband_at<catenae::q15, r<4, 1>, Profile, Divisor>();
        const double down = stopband_at<catenae::q15, r<1, 4>, Profile, Divisor>();
        const double w31  = stopband_at<catenae::q31, r<1, 4>, Profile, Divisor>();
        const auto   what =
            std::string(q::profile_names[q::profile_index<Profile>()]) + ", divisor " + std::to_string(Divisor);
        EXPECT_NEAR(up, stated, 0.5) << what;
        EXPECT_NEAR(down, up, 1e-9) << what;
        EXPECT_LE(w31, -(static_cast<double>(Profile::attenuation_db) + 0.9)) << what << ": Q31 keeps the stopband";
        if constexpr (Profile::attenuation_db < 100) {
            EXPECT_LE(up, -70.0) << what << ": the 70 dB tier";
        }
    }

    // SampleRateTap's rows of the 4th-band stage at every design divisor the coverage matrix runs
    // it at, measured 2026-11-21 (GCC 13, x86-64): the worst -70.9 dB, at the m = 4 design.
    //
    // Verifies CAT-PROFILE-001.
    TEST(rational_fixed_point_stopbands, TheFourthBandsRelaxedQ15TablesAttainTheirStatedStopbands) {
        fourth_band_at<catenae::super_economy, 2>(-70.9);
        fourth_band_at<catenae::super_economy, 3>(-70.9);
        fourth_band_at<catenae::super_economy, 4>(-73.0);
        fourth_band_at<catenae::super_economy, 6>(-73.3);
        fourth_band_at<catenae::super_economy, 8>(-73.4);
        fourth_band_at<catenae::super_economy, 12>(-73.4);
        fourth_band_at<catenae::economy, 2>(-70.9);
        fourth_band_at<catenae::economy, 3>(-70.9);
        fourth_band_at<catenae::economy, 4>(-70.9);
        fourth_band_at<catenae::economy, 6>(-73.3);
        fourth_band_at<catenae::economy, 8>(-73.3);
        fourth_band_at<catenae::economy, 12>(-73.4);
        fourth_band_at<catenae::balanced, 2>(-74.7);
        fourth_band_at<catenae::balanced, 3>(-70.9);
        fourth_band_at<catenae::balanced, 4>(-70.9);
        fourth_band_at<catenae::balanced, 6>(-73.3);
        fourth_band_at<catenae::balanced, 8>(-73.3);
        fourth_band_at<catenae::balanced, 12>(-73.4);
        fourth_band_at<catenae::transparent, 2>(-82.8);
        fourth_band_at<catenae::transparent, 3>(-84.0);
        fourth_band_at<catenae::transparent, 4>(-84.0);
        fourth_band_at<catenae::transparent, 6>(-84.1);
        fourth_band_at<catenae::transparent, 8>(-84.1);
        fourth_band_at<catenae::transparent, 12>(-84.1);
    }

    /// A band's stage at transparent and divisor 2: SampleRateTap's stated Q15 stopband within
    /// 0.5 dB, up and down alike, and Q31 keeping the stopband both ways.
    template <std::size_t Band>
    void transparent_tier_at(double stated) {
        using tra           = catenae::transparent;
        const double up     = stopband_at<catenae::q15, r<Band, 1>, tra, 2>();
        const double down   = stopband_at<catenae::q15, r<1, Band>, tra, 2>();
        const double up31   = stopband_at<catenae::q31, r<Band, 1>, tra, 2>();
        const double down31 = stopband_at<catenae::q31, r<1, Band>, tra, 2>();
        EXPECT_NEAR(up, stated, 0.5) << "by " << Band;
        EXPECT_NEAR(down, up, 1e-9) << "by " << Band;
        EXPECT_LE(up31, -120.9) << "up " << Band << ": Q31 keeps the stopband";
        EXPECT_LE(down31, -120.9) << "down " << Band << ": Q31 keeps the stopband";
    }

    // The designs only the 120 dB tier's chains run, by 6 and by 8 at divisor 2: -85.0 and
    // -82.6 dB in Q15, the format's floor, short of the 120 dB promise, which is float's and
    // Q31's.
    //
    // Verifies CAT-PROFILE-001.
    TEST(rational_fixed_point_stopbands, TheTransparentTiersRelaxedQ15TablesAttainTheirStatedStopbands) {
        transparent_tier_at<6>(-85.0);
        transparent_tier_at<8>(-82.6);
    }

#endif // !defined(CATENAE_TEST_EMULATED)

} // namespace
