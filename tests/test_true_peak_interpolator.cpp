/// @file test_true_peak_interpolator.cpp
/// @brief BS.1770-4 Annex 2's interpolator (include/catenae/true_peak_interpolator.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "analyzer_support.h"
#include "catenae/true_peak_interpolator.h"
#include "catenae/true_peak_meter.h"

namespace {

    using analyzer_test::formats;

    template <typename S>
    class true_peak_interpolator : public ::testing::Test {};

    TYPED_TEST_SUITE(true_peak_interpolator, formats, );

    /// BS.1770-4 Annex 2's table as printed, phase by phase.
    constexpr double k_annex[4][12] = {
        {0.0017089843750, 0.0109863281250, -0.0196533203125, 0.0332031250000, -0.0594482421875, 0.1373291015625,
         0.9721679687500, -0.1022949218750, 0.0476074218750, -0.0266113281250, 0.0148925781250, -0.0083007812500},
        {-0.0291748046875, 0.0292968750000, -0.0517578125000, 0.0891113281250, -0.1665039062500, 0.4650878906250,
         0.7797851562500, -0.2003173828125, 0.1015625000000, -0.0582275390625, 0.0330810546875, -0.0189208984375},
        {-0.0189208984375, 0.0330810546875, -0.0582275390625, 0.1015625000000, -0.2003173828125, 0.7797851562500,
         0.4650878906250, -0.1665039062500, 0.0891113281250, -0.0517578125000, 0.0292968750000, -0.0291748046875},
        {-0.0083007812500, 0.0148925781250, -0.0266113281250, 0.0476074218750, -0.1022949218750, 0.9721679687500,
         0.1373291015625, -0.0594482421875, 0.0332031250000, -0.0196533203125, 0.0109863281250, 0.0017089843750},
    };

    template <typename S>
    using interpolator_of = catenae::true_peak_interpolator<S>;

    template <typename S>
    using point_of = typename interpolator_of<S>::point_type;

    /// Row k's dot with `w`, written here as the requirement words it: from zero, in the point's
    /// type, in tap order, each tap the printed number in S or times 2^13.
    template <typename S>
    point_of<S> dot(std::size_t k, const std::array<catenae::storage_t<S>, 12>& w) {
        using point = point_of<S>;
        point sum{};
        for (std::size_t m = 0; m < 12; ++m) {
            point tap{};
            if constexpr (catenae::format_traits<S>::is_fixed_point) {
                tap = static_cast<point>(std::llround(k_annex[k][m] * 8192.0));
            }
            else {
                tap = static_cast<point>(k_annex[k][m]);
            }
            sum += tap * static_cast<point>(w[m]);
        }
        return sum;
    }

    template <typename S>
    std::array<point_of<S>, 4> points_of(const std::array<catenae::storage_t<S>, 12>& w) {
        return interpolator_of<S>::points(catenae::span<const catenae::storage_t<S>, 12>(w));
    }

    // @relation(CAT-TRUE-PEAK-INTERPOLATOR-001, scope=function)
    TYPED_TEST(true_peak_interpolator, TapsAreTheAnnexs) {
        using format = TypeParam;
        using interp = interpolator_of<format>;
        static_assert(interp::fraction_bits == 13, "multiples of 2^-13");
        constexpr auto taps = interp::taps; // in a constant expression
        for (std::size_t k = 0; k < 4; ++k) {
            for (std::size_t j = 0; j < 12; ++j) {
                if constexpr (catenae::format_traits<format>::is_fixed_point) {
                    EXPECT_EQ(static_cast<std::int64_t>(taps[k][j]), std::llround(k_annex[k][j] * 8192.0))
                        << "row " << k << ", tap " << j;
                    EXPECT_EQ(static_cast<double>(taps[k][j]) / 8192.0, k_annex[k][j]);
                }
                else {
                    EXPECT_EQ(static_cast<double>(taps[k][j]), k_annex[k][j]) << "row " << k << ", tap " << j;
                }
            }
        }
    }

    // @relation(CAT-TRUE-PEAK-INTERPOLATOR-002, scope=function)
    TEST(true_peak_interpolator, PointTypes) {
        static_assert(std::is_same<point_of<float>, float>::value, "float's own");
        static_assert(std::is_same<point_of<double>, double>::value, "double's own");
        static_assert(std::is_same<point_of<catenae::q15>, std::int32_t>::value, "32 bits from 16-bit words");
        static_assert(std::is_same<point_of<catenae::q31>, std::int64_t>::value, "64 bits from 32-bit words");
        static_assert(std::is_same<point_of<catenae::q4_27>, std::int64_t>::value, "64 bits from 32-bit words");
        static_assert(std::is_same<catenae::true_peak_meter<float, 2, 8>::peak_type, point_of<float>>::value,
                      "the meter's peak");
        static_assert(
            std::is_same<catenae::true_peak_meter<catenae::q15, 1, 8>::peak_type, point_of<catenae::q15>>::value,
            "the meter's peak");
        static_assert(
            std::is_same<catenae::true_peak_meter<catenae::q31, 1, 8>::peak_type, point_of<catenae::q31>>::value,
            "the meter's peak");
        SUCCEED();
    }

    // @relation(CAT-TRUE-PEAK-INTERPOLATOR-003, scope=function)
    TYPED_TEST(true_peak_interpolator, PointsAreTheRowsDottedInTapOrder) {
        using format  = TypeParam;
        using value   = catenae::storage_t<format>;
        const auto in = analyzer_test::noise<format>(12 * 200, 31);
        for (std::size_t n = 0; n < 200; ++n) {
            std::array<value, 12> w{};
            for (std::size_t m = 0; m < 12; ++m) {
                w[m] = in[n * 12 + m];
            }
            const auto got = points_of<format>(w);
            for (std::size_t k = 0; k < 4; ++k) {
                EXPECT_TRUE(analyzer_test::same_bits(got[k], dot<format>(k, w))) << "window " << n << ", row " << k;
            }
        }
        if constexpr (catenae::format_traits<format>::is_fixed_point) {
            // Each row's largest sums: the extremes in the signs of its row, and against them.
            for (std::size_t k = 0; k < 4; ++k) {
                for (const bool with : {true, false}) {
                    std::array<value, 12> w{};
                    std::int64_t          want = 0;
                    for (std::size_t m = 0; m < 12; ++m) {
                        const bool up = (k_annex[k][m] > 0) == with;
                        w[m]          = up ? std::numeric_limits<value>::max() : std::numeric_limits<value>::min();
                        want += std::llround(k_annex[k][m] * 8192.0) * static_cast<std::int64_t>(w[m]);
                    }
                    EXPECT_EQ(static_cast<std::int64_t>(points_of<format>(w)[k]), want) << "row " << k;
                }
            }
        }
        else {
            // No magnitude: a NaN among the frames is a NaN point, and a negative point stays negative.
            std::array<value, 12> w{};
            w[6]         = value{-1};
            const auto p = points_of<format>(w);
            EXPECT_EQ(p[0], static_cast<value>(-k_annex[0][6]));
            w[3]         = std::numeric_limits<value>::quiet_NaN();
            const auto q = points_of<format>(w);
            for (std::size_t k = 0; k < 4; ++k) {
                EXPECT_TRUE(std::isnan(q[k])) << "row " << k;
            }
        }
    }

    /// Frame f's largest magnitude on channel c of an interleaved input of `ch` channels, from the
    /// interpolator's points of its last 12 frames, frames before the first zero.
    template <typename S>
    point_of<S> largest_of(const std::vector<catenae::storage_t<S>>& in, std::size_t ch, std::size_t f, std::size_t c) {
        using value = catenae::storage_t<S>;
        using point = point_of<S>;
        std::array<value, 12> w{};
        for (std::size_t m = 0; m < 12; ++m) {
            const auto at = static_cast<std::ptrdiff_t>(f) - static_cast<std::ptrdiff_t>(11 - m);
            w[m]          = at < 0 ? value{} : in[static_cast<std::size_t>(at) * ch + c];
        }
        point largest{};
        for (const point p : points_of<S>(w)) {
            const point a = p < point{} ? static_cast<point>(-p) : p;
            largest       = a > largest ? a : largest;
        }
        return largest;
    }

    // @relation(CAT-TRUE-PEAK-INTERPOLATOR-004, scope=function)
    TYPED_TEST(true_peak_interpolator, TheMeterReadsThroughIt) {
        using format              = TypeParam;
        using point               = point_of<format>;
        constexpr std::size_t ch  = 2;
        constexpr std::size_t hop = 16;
        using meter_t             = catenae::true_peak_meter<format, ch, hop>;
        const auto        in      = analyzer_test::noise<format>(hop * 23 * ch, 5);
        const std::size_t frames  = in.size() / ch;
        const auto        got     = analyzer_test::results_of(meter_t{}, in, 7, 3);
        ASSERT_EQ(got.size(), frames / hop);
        for (std::size_t i = 0; i < got.size(); ++i) {
            for (std::size_t c = 0; c < ch; ++c) {
                point largest{};
                for (std::size_t f = i * hop; f < (i + 1) * hop; ++f) {
                    const point a = largest_of<format>(in, ch, f, c);
                    largest       = a > largest ? a : largest;
                }
                EXPECT_TRUE(analyzer_test::same_bits(got[i][c], largest)) << "hop " << i << ", channel " << c;
            }
        }
    }

} // namespace
