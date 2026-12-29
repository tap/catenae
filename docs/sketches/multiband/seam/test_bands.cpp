// Copyright 2026 Timothy Place

/// @file test_bands.cpp
/// @brief The band lists of sketch/bands.h: the standard maker against the standard's formula in
/// long double, its refusals, the plain and explicit makers, the edges and the crossover
/// frequencies, and the conversion to cycles per sample.
///
/// Throwaway (docs/sketches/multiband). Every reference is computed here, in long double, from the
/// formula the maker's comment states; nothing is read from the sketch's model. A line that opens
/// "[ seam ]" is a number seam/README.md quotes.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "catenae/expected.h"
#include "catenae/svf_design.h"
#include "sketch/bands.h"

namespace {

    using catenae::status;
    using sketch::at_rate;
    using sketch::band_edges;
    using sketch::bands;
    using sketch::crossover_frequencies;
    using sketch::explicit_bands;
    using sketch::normalized_bands;
    using sketch::spaced_bands;
    using sketch::standard_bands;

    /// A count and a long double as printf takes them on every target: newlib's does not read
    /// `%zu` or `%Lf`.
    unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    double plain(long double x) {
        return static_cast<double>(x);
    }

    /// Why `made` was refused; 0, which is no status, where it was not.
    template <typename E>
    int refusal(const E& made) {
        return made.has_value() ? 0 : static_cast<int>(made.error());
    }

    constexpr int k_invalid = static_cast<int>(status::invalid_argument);
    constexpr int k_range   = static_cast<int>(status::out_of_range);

    /// Whether long double carries more than a double here: it does on x86-64 and does not on Arm.
    constexpr bool k_wide = std::numeric_limits<long double>::digits > std::numeric_limits<double>::digits;

    /// How far `got` stands from `want`, in units of R's last place at `want`.
    template <typename R>
    long double ulps(R got, long double want) {
        const R           near = static_cast<R>(want);
        const R           next = std::nextafter(near, std::numeric_limits<R>::infinity());
        const long double unit = static_cast<long double>(next) - static_cast<long double>(near);
        return std::fabs(static_cast<long double>(got) - want) / unit;
    }

    /// The standard's exact centre of the third-octave band n places from 1 kHz, 1000 10^(n/10) Hz.
    long double third_octave(int n) {
        return 1000.0L * std::pow(10.0L, static_cast<long double>(n) / 10.0L);
    }

    /// The standard's exact centre of the octave band n places from 1 kHz, 1000 10^(3n/10) Hz.
    long double octave(int n) {
        return 1000.0L * std::pow(10.0L, 3.0L * static_cast<long double>(n) / 10.0L);
    }

    /// The bound on a centre read against a reference this test computes: half a last place and the
    /// reference's own error where long double is wider than R. Where it is not, on Arm, a double
    /// centre is read against a double `pow`, newlib's, which stands up to 3 last places from the
    /// formula itself (the centres are the same literals on every target): 4 there.
    template <typename R>
    constexpr long double exact_bound() {
        return (k_wide || std::is_same<R, float>::value) ? 0.5005L : 4.0L;
    }

    /// The nominal labels from 1 Hz to 100 kHz, as the standard's table prints them: written here
    /// from recall, as bands.h's are, and apart from them.
    constexpr std::array<double, 51> k_labels = {
        1.0,     1.25,    1.6,     2.0,     2.5,     3.15,    4.0,     5.0,     6.3,     8.0,     10.0,
        12.5,    16.0,    20.0,    25.0,    31.5,    40.0,    50.0,    63.0,    80.0,    100.0,   125.0,
        160.0,   200.0,   250.0,   315.0,   400.0,   500.0,   630.0,   800.0,   1000.0,  1250.0,  1600.0,
        2000.0,  2500.0,  3150.0,  4000.0,  5000.0,  6300.0,  8000.0,  10000.0, 12500.0, 16000.0, 20000.0,
        25000.0, 31500.0, 40000.0, 50000.0, 63000.0, 80000.0, 100000.0};

    // A list is a constant: made, and read, where no code runs.
    constexpr auto k_graphic = standard_bands<10>(31.5f, 16000.0f);
    static_assert(k_graphic.has_value(), "a graphic EQ's ten octaves are a constant");
    constexpr auto k_graphic_splits = crossover_frequencies(*k_graphic);
    static_assert(k_graphic_splits.size() == 9, "N - 1 crossovers");
    constexpr auto k_at_48k = at_rate<float>(*k_graphic, 48000);
    static_assert(k_at_48k.has_value(), "ten octaves at 48 kHz");
    static_assert(!standard_bands<9>(31.5, 16000.0).has_value(), "a refusal is a constant too");
    static_assert(spaced_bands<24>(100.0f, 8000.0f).has_value(), "the plain maker is a constant");
    static_assert(std::is_trivially_copyable<bands<float, 31>>::value && std::is_aggregate<bands<float, 31>>::value,
                  "a list is a plain aggregate");
    static_assert(sizeof(bands<float, 31>) == 2 * 31 * sizeof(float), "a centre and a Q a band, and nothing else");
    static_assert(!std::is_convertible<bands<float, 4>, normalized_bands<float, 4>>::value
                      && !std::is_convertible<normalized_bands<float, 4>, bands<float, 4>>::value,
                  "hertz and cycles per sample are two types");

    template <typename R>
    class bands_in : public ::testing::Test {};
    using reals = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(bands_in, reals, );

    // The maintainer's own example: 10 bands, 31.5 and 16000.
    TYPED_TEST(bands_in, ten_bands_from_31_5_to_16000_are_the_octave_centres) {
        using R         = TypeParam;
        const auto made = standard_bands<10>(R(31.5), R(16000));
        ASSERT_TRUE(made.has_value());
        long double worst = 0.0L;
        for (std::size_t i = 0; i < 10; ++i) {
            const long double want = octave(static_cast<int>(i) - 5);
            worst                  = std::fmax(worst, ulps(made->centre[i], want));
            EXPECT_LE(ulps(made->centre[i], want), exact_bound<R>()) << "band " << i;
        }
        std::printf("[ seam ] standard octaves, 10 from 31.5 Hz, %s: worst %.4f of a last place from 1000 10^(3n/10)\n",
                    sizeof(R) == 4 ? "float" : "double", plain(worst));
        // The nominal ends are labels: the exact ends are not 31.5 and 16000.
        EXPECT_NEAR(static_cast<double>(made->centre[0]), 31.6227766, 1e-5);
        EXPECT_NEAR(static_cast<double>(made->centre[9]), 15848.9319, 1e-2);
    }

    TYPED_TEST(bands_in, thirty_one_bands_from_20_to_20000_are_the_third_octave_centres) {
        using R         = TypeParam;
        const auto made = standard_bands<31>(R(20), R(20000));
        ASSERT_TRUE(made.has_value());
        long double worst = 0.0L;
        for (std::size_t i = 0; i < 31; ++i) {
            const long double want = third_octave(static_cast<int>(i) - 17);
            worst                  = std::fmax(worst, ulps(made->centre[i], want));
            EXPECT_LE(ulps(made->centre[i], want), exact_bound<R>()) << "band " << i;
        }
        std::printf(
            "[ seam ] standard third-octaves, 31 from 20 Hz, %s: worst %.4f of a last place from 1000 10^(n/10)\n",
            sizeof(R) == 4 ? "float" : "double", plain(worst));
        EXPECT_EQ(made->centre[17], R(1000));
    }

    /// Every third-octave series of N bands the table holds, and every octave one: how many were
    /// made, each centre against the formula.
    template <typename R, std::size_t N>
    std::size_t every_series(long double& worst) {
        std::size_t made = 0;
        for (std::size_t low = 0; low + (N - 1) < k_labels.size(); ++low) {
            const auto third = standard_bands<N>(static_cast<R>(k_labels[low]), static_cast<R>(k_labels[low + N - 1]));
            EXPECT_TRUE(third.has_value()) << N << " third-octaves from " << k_labels[low];
            if (third.has_value()) {
                ++made;
                for (std::size_t i = 0; i < N; ++i) {
                    const long double want = third_octave(static_cast<int>(low + i) - 30);
                    worst                  = std::fmax(worst, ulps(third->centre[i], want));
                    EXPECT_LE(ulps(third->centre[i], want), exact_bound<R>());
                }
            }
        }
        for (std::size_t low = 0; low + 3 * (N - 1) < k_labels.size(); ++low) {
            const auto oct =
                standard_bands<N>(static_cast<R>(k_labels[low]), static_cast<R>(k_labels[low + 3 * (N - 1)]));
            // An octave series is on the octave centres, 1000 10^(3n/10): every third label from 1.
            EXPECT_EQ(oct.has_value(), low % 3 == 0) << N << " octaves from " << k_labels[low];
            if (oct.has_value()) {
                ++made;
                for (std::size_t i = 0; i < N; ++i) {
                    const long double want = octave((static_cast<int>(low) - 30) / 3 + static_cast<int>(i));
                    worst                  = std::fmax(worst, ulps(oct->centre[i], want));
                    EXPECT_LE(ulps(oct->centre[i], want), exact_bound<R>());
                }
            }
            else {
                EXPECT_EQ(refusal(oct), k_invalid);
            }
        }
        return made;
    }

    /// Every series of every count the labels name, from 2 bands to 51.
    template <typename R, std::size_t... I>
    std::size_t every_count(long double& worst, std::index_sequence<I...>) {
        return (every_series<R, I + 2>(worst) + ...);
    }

    TYPED_TEST(bands_in, every_series_the_labels_name_is_the_formula_s) {
        using R                  = TypeParam;
        long double       worst  = 0.0L;
        const std::size_t series = every_count<R>(worst, std::make_index_sequence<k_labels.size() - 1>{});
        // 51 labels make 51 * 50 / 2 pairs of ends of a third-octave series, and the 17 of them on the
        // octave series 17 * 16 / 2 more.
        EXPECT_EQ(series, 1275U + 136U);
        std::printf("[ seam ] standard series made, %s: %lu, worst centre %.4f of a last place from the formula\n",
                    sizeof(R) == 4 ? "float" : "double", count(series), plain(worst));
    }

    TYPED_TEST(bands_in, a_label_is_within_one_percent_of_its_exact_centre) {
        using R = TypeParam;
        // What the recalled labels are checked against here: each names the band whose exact centre
        // it is nearest, and stands within 1 % of it (1.6 for 1.585 is the furthest).
        double furthest = 0.0;
        for (std::size_t m = 0; m + 1 < k_labels.size(); ++m) {
            const auto pair = standard_bands<2>(static_cast<R>(k_labels[m]), static_cast<R>(k_labels[m + 1]));
            ASSERT_TRUE(pair.has_value()) << k_labels[m];
            const double exact = static_cast<double>(pair->centre[0]);
            furthest           = std::fmax(furthest, std::fabs(k_labels[m] - exact) / exact);
            EXPECT_LT(std::fabs(k_labels[m] - exact) / exact, 0.01) << k_labels[m];
        }
        std::printf("[ seam ] a nominal label's distance from its exact centre, %s: at most %.3f %%\n",
                    sizeof(R) == 4 ? "float" : "double", 100.0 * furthest);
    }

    TYPED_TEST(bands_in, a_count_and_ends_that_are_no_series_are_refused) {
        using R            = TypeParam;
        constexpr R k_nan  = std::numeric_limits<R>::quiet_NaN();
        constexpr R k_huge = std::numeric_limits<R>::infinity();
        // The wrong count for the ends: nine or eleven bands from 31.5 Hz to 16 kHz.
        EXPECT_EQ(refusal(standard_bands<9>(R(31.5), R(16000))), k_invalid);
        EXPECT_EQ(refusal(standard_bands<11>(R(31.5), R(16000))), k_invalid);
        EXPECT_EQ(refusal(standard_bands<30>(R(20), R(20000))), k_invalid);
        EXPECT_EQ(refusal(standard_bands<32>(R(20), R(20000))), k_invalid);
        // An end that is no label: the exact centre is not its own label, nor is a near number.
        EXPECT_EQ(refusal(standard_bands<10>(R(31.6227766), R(16000))), k_invalid);
        EXPECT_EQ(refusal(standard_bands<10>(R(30), R(16000))), k_invalid);
        EXPECT_EQ(refusal(standard_bands<10>(R(31.5), R(16001))), k_invalid);
        EXPECT_EQ(refusal(standard_bands<10>(R(31.5), R(15848.9319))), k_invalid);
        EXPECT_EQ(refusal(standard_bands<10>(R(32), R(16000))), k_invalid);
        // Labels the table does not reach: below 1 Hz and above 100 kHz.
        EXPECT_EQ(refusal(standard_bands<2>(R(0.8), R(1))), k_invalid);
        EXPECT_EQ(refusal(standard_bands<2>(R(100000), R(125000))), k_invalid);
        // Octaves apart, and not on the octave centres: 20, 40, 80, 160 are third-octave labels.
        EXPECT_EQ(refusal(standard_bands<4>(R(20), R(160))), k_invalid);
        EXPECT_TRUE(standard_bands<4>(R(16), R(125)).has_value());
        // Fifteen bands two thirds of an octave apart, a graphic equaliser's series these makers do not name.
        EXPECT_EQ(refusal(standard_bands<15>(R(25), R(16000))), k_invalid);
        // The ends the wrong way round, the same, and not numbers.
        EXPECT_EQ(refusal(standard_bands<10>(R(16000), R(31.5))), k_invalid);
        EXPECT_EQ(refusal(standard_bands<2>(R(1000), R(1000))), k_invalid);
        EXPECT_EQ(refusal(standard_bands<10>(k_nan, R(16000))), k_invalid);
        EXPECT_EQ(refusal(standard_bands<10>(R(31.5), k_nan)), k_invalid);
        EXPECT_EQ(refusal(standard_bands<10>(R(31.5), k_huge)), k_invalid);
        EXPECT_EQ(refusal(standard_bands<10>(R(-31.5), R(16000))), k_invalid);
        EXPECT_EQ(refusal(standard_bands<10>(R(0), R(16000))), k_invalid);
        // A label that was computed is still its label: a last place or two off.
        const R computed = std::nextafter(R(31.5), R(32));
        EXPECT_TRUE(standard_bands<10>(computed, R(16000)).has_value());
    }

    /// The plain maker at N bands from `low` to `high`: its ends exact, every centre against
    /// low (high / low)^(i / (N - 1)) in long double. Returns the worst distance in last places.
    template <typename R, std::size_t N>
    long double spaced(R low, R high) {
        const auto made = spaced_bands<N>(low, high);
        EXPECT_TRUE(made.has_value());
        if (!made.has_value()) {
            return 0.0L;
        }
        EXPECT_EQ(made->centre[0], low);
        EXPECT_EQ(made->centre[N - 1], high);
        long double worst = 0.0L;
        long double ratio = 0.0L;
        for (std::size_t i = 0; i < N; ++i) {
            const long double want = static_cast<long double>(low)
                                     * std::pow(static_cast<long double>(high) / static_cast<long double>(low),
                                                static_cast<long double>(i) / static_cast<long double>(N - 1));
            worst = std::fmax(worst, ulps(made->centre[i], want));
            ratio = std::fmax(ratio, std::fabs(static_cast<long double>(made->centre[i]) - want) / want);
            if (i > 0) {
                EXPECT_LT(made->centre[i - 1], made->centre[i]);
            }
        }
        // A centre is the ratio's root raised to at most half the count, the root within a last
        // place: so it stands within the count of last places, and a few.
        EXPECT_LE(worst, static_cast<long double>(N) / 2.0L + 4.0L) << N << " bands";
        std::printf(
            "[ seam ] plain spacing, %s, %3lu bands from %g to %g: worst centre %.2f last places, %.2e of its value\n",
            sizeof(R) == 4 ? "float" : "double", count(N), static_cast<double>(low), static_cast<double>(high),
            plain(worst), plain(ratio));
        return worst;
    }

    // More centres than R has numbers between the ends: 64 from 1000 to 1000.002 Hz in `float`, which has 32
    // there; three neighbours each a last place apart ascend, and the middle one's edges may be one number.
    TYPED_TEST(bands_in, a_list_that_cannot_ascend_is_refused) {
        using R      = TypeParam;
        const R next = std::nextafter(R(1000), R(2000));
        EXPECT_EQ(refusal(spaced_bands<64>(R(1000), next)), k_invalid);
        EXPECT_EQ(refusal(spaced_bands<3>(R(1000), next)), k_invalid);
        EXPECT_TRUE(spaced_bands<2>(R(1000), R(1001)).has_value());
        EXPECT_EQ(refusal(spaced_bands<64>(1000.0F, 1000.002F)), k_invalid);
        EXPECT_TRUE(spaced_bands<64>(1000.0, 1000.002).has_value());
        std::size_t made = 0;
        std::size_t kept = 0;
        R           low  = R(1000);
        for (int i = 0; i < 1000; ++i) {
            const R    mid  = std::nextafter(low, R(2000));
            const auto list = sketch::explicit_bands(std::array<R, 3>{low, mid, std::nextafter(mid, R(2000))});
            made += list.has_value() ? 1U : 0U;
            for (std::size_t b = 0; list.has_value() && b < 3; ++b) {
                kept += std::isfinite(list->q[b]) && list->q[b] > R(0) ? 1U : 0U;
            }
            low = mid;
        }
        EXPECT_EQ(kept, 3 * made) << "a list that is made has every Q";
        std::printf("[ seam ] three centres a last place apart, 1000 lists from 1000 Hz, %s: %lu made\n",
                    sizeof(R) == 4 ? "float" : "double", count(made));
    }

    TYPED_TEST(bands_in, any_count_is_spaced_evenly_through_exactly_the_two_numbers) {
        using R           = TypeParam;
        long double worst = 0.0L;
        worst             = std::fmax(worst, spaced<R, 2>(R(100), R(8000)));
        worst             = std::fmax(worst, spaced<R, 3>(R(100), R(8000)));
        worst             = std::fmax(worst, spaced<R, 4>(R(80), R(12000)));
        worst             = std::fmax(worst, spaced<R, 7>(R(33.3), R(17777.7)));
        worst             = std::fmax(worst, spaced<R, 10>(R(31.5), R(16000)));
        worst             = std::fmax(worst, spaced<R, 16>(R(20), R(20000)));
        worst             = std::fmax(worst, spaced<R, 24>(R(100), R(8000)));
        worst             = std::fmax(worst, spaced<R, 31>(R(20), R(20000)));
        worst             = std::fmax(worst, spaced<R, 64>(R(20), R(20000)));
        worst             = std::fmax(worst, spaced<R, 5>(R(1000), R(1001)));
        worst             = std::fmax(worst, spaced<R, 33>(R(0.001), R(1.0e6)));
        worst             = std::fmax(worst, spaced<R, 200>(R(20), R(20000)));
        // 10 bands from 31.5 to 16000 by this maker are not the standard's: they pass through the
        // two numbers themselves.
        const auto plain    = spaced_bands<10>(R(31.5), R(16000));
        const auto standard = standard_bands<10>(R(31.5), R(16000));
        ASSERT_TRUE(plain.has_value() && standard.has_value());
        EXPECT_EQ(plain->centre[0], R(31.5));
        EXPECT_NE(plain->centre[0], standard->centre[0]);
    }

    TYPED_TEST(bands_in, the_plain_maker_refuses_ends_it_cannot_space) {
        using R = TypeParam;
        EXPECT_EQ(refusal(spaced_bands<4>(R(100), R(100))), k_invalid);
        EXPECT_EQ(refusal(spaced_bands<4>(R(8000), R(100))), k_invalid);
        EXPECT_EQ(refusal(spaced_bands<4>(R(0), R(100))), k_invalid);
        EXPECT_EQ(refusal(spaced_bands<4>(R(-1), R(100))), k_invalid);
        EXPECT_EQ(refusal(spaced_bands<4>(std::numeric_limits<R>::quiet_NaN(), R(100))), k_invalid);
        EXPECT_EQ(refusal(spaced_bands<4>(R(100), std::numeric_limits<R>::infinity())), k_invalid);
    }

    TYPED_TEST(bands_in, explicit_centres_are_kept_and_checked) {
        using R                        = TypeParam;
        const std::array<R, 4> centres = {R(120), R(700), R(2400), R(9000)};
        const auto             made    = explicit_bands(centres);
        ASSERT_TRUE(made.has_value());
        EXPECT_EQ(made->centre, centres);
        const std::array<R, 4> q    = {R(0.7), R(2), R(2), R(20)};
        const auto             both = explicit_bands(centres, q);
        ASSERT_TRUE(both.has_value());
        EXPECT_EQ(both->centre, centres);
        EXPECT_EQ(both->q, q);
        const std::array<R, 1> one   = {R(1000)};
        const std::array<R, 1> one_q = {R(4)};
        EXPECT_TRUE(explicit_bands(one, one_q).has_value());

        EXPECT_EQ(refusal(explicit_bands(std::array<R, 3>{R(100), R(100), R(200)})), k_invalid);
        EXPECT_EQ(refusal(explicit_bands(std::array<R, 3>{R(200), R(100), R(400)})), k_invalid);
        EXPECT_EQ(refusal(explicit_bands(std::array<R, 3>{R(0), R(100), R(400)})), k_invalid);
        EXPECT_EQ(refusal(explicit_bands(std::array<R, 3>{R(-5), R(100), R(400)})), k_invalid);
        EXPECT_EQ(refusal(explicit_bands(std::array<R, 3>{R(50), std::numeric_limits<R>::quiet_NaN(), R(400)})),
                  k_invalid);
        EXPECT_EQ(refusal(explicit_bands(std::array<R, 3>{R(50), R(100), std::numeric_limits<R>::infinity()})),
                  k_invalid);
        EXPECT_EQ(refusal(explicit_bands(centres, std::array<R, 4>{R(1), R(0), R(1), R(1)})), k_invalid);
        EXPECT_EQ(refusal(explicit_bands(centres, std::array<R, 4>{R(1), R(1), R(-1), R(1)})), k_invalid);
        EXPECT_EQ(
            refusal(explicit_bands(centres, std::array<R, 4>{R(1), R(1), R(1), std::numeric_limits<R>::quiet_NaN()})),
            k_invalid);
    }

    TYPED_TEST(bands_in, the_edges_and_the_crossovers_are_the_geometric_means) {
        using R               = TypeParam;
        long double worst     = 0.0L;
        const auto  each_list = [&worst](const auto& list) {
            const std::size_t n     = list.centre.size();
            const auto        edge  = band_edges(list);
            const auto        split = crossover_frequencies(list);
            ASSERT_EQ(edge.size(), n + 1);
            ASSERT_EQ(split.size(), n - 1);
            for (std::size_t i = 0; i + 1 < n; ++i) {
                const long double want =
                    std::sqrt(static_cast<long double>(list.centre[i]) * static_cast<long double>(list.centre[i + 1]));
                worst = std::fmax(worst, ulps(split[i], want));
                EXPECT_LE(ulps(split[i], want), 2.0L) << "split " << i;
                // A crossover is an inner edge, the same bits.
                EXPECT_EQ(split[i], edge[i + 1]);
                EXPECT_LT(list.centre[i], split[i]);
                EXPECT_LT(split[i], list.centre[i + 1]);
            }
            // The ends' outer edges mirror the inner ones: centre^2 = lower upper.
            const double low  = static_cast<double>(edge[0]) * static_cast<double>(edge[1]);
            const double high = static_cast<double>(edge[n - 1]) * static_cast<double>(edge[n]);
            const double c0   = static_cast<double>(list.centre[0]);
            const double cn   = static_cast<double>(list.centre[n - 1]);
            EXPECT_NEAR(low / (c0 * c0), 1.0, sizeof(R) == 4 ? 1e-6 : 1e-14);
            EXPECT_NEAR(high / (cn * cn), 1.0, sizeof(R) == 4 ? 1e-6 : 1e-14);
        };
        each_list(*standard_bands<10>(R(31.5), R(16000)));
        each_list(*standard_bands<31>(R(20), R(20000)));
        each_list(*spaced_bands<24>(R(100), R(8000)));
        each_list(*spaced_bands<2>(R(300), R(3000)));
        each_list(*explicit_bands(std::array<R, 4>{R(120), R(700), R(2400), R(9000)}));
        each_list(*at_rate<R>(*standard_bands<10>(R(31.5), R(16000)), 48000));
        std::printf(
            "[ seam ] crossover frequencies, six lists, %s: worst %.4f of a last place from sqrt(c[i] c[i+1])\n",
            sizeof(R) == 4 ? "float" : "double", plain(worst));
        // The crossovers of the ten octaves are the standard's band edges, 1000 10^((3n + 1.5)/10).
        const auto splits = crossover_frequencies(*standard_bands<10>(R(31.5), R(16000)));
        for (std::size_t i = 0; i < splits.size(); ++i) {
            const long double want =
                1000.0L * std::pow(10.0L, (3.0L * (static_cast<long double>(i) - 5.0L) + 1.5L) / 10.0L);
            EXPECT_LE(ulps(splits[i], want), 3.0L) << "split " << i;
        }
    }

    TYPED_TEST(bands_in, a_band_s_q_is_its_spacing_s_until_it_is_set) {
        using R              = TypeParam;
        const double near    = sizeof(R) == 4 ? 2e-5 : 1e-12;
        const auto   octaves = *standard_bands<10>(R(31.5), R(16000));
        const auto   thirds  = *standard_bands<31>(R(20), R(20000));
        // Centre over the width between the geometric means: 1 / (r^(1/2) - r^(-1/2)) at ratio r.
        const double octave_q = 1.0 / (std::pow(10.0, 0.15) - std::pow(10.0, -0.15));
        const double third_q  = 1.0 / (std::pow(10.0, 0.05) - std::pow(10.0, -0.05));
        for (const R q : octaves.q) {
            EXPECT_NEAR(static_cast<double>(q), octave_q, octave_q * near);
        }
        for (const R q : thirds.q) {
            EXPECT_NEAR(static_cast<double>(q), third_q, third_q * near);
        }
        std::printf("[ seam ] the spacing's own Q, %s: octaves %.4f, third-octaves %.4f\n",
                    sizeof(R) == 4 ? "float" : "double", static_cast<double>(octaves.q[5]),
                    static_cast<double>(thirds.q[17]));
        // An uneven list: each band's own neighbours decide.
        const std::array<R, 3> centres = {R(100), R(400), R(800)};
        const auto             uneven  = *explicit_bands(centres);
        const auto             edge    = band_edges(uneven);
        for (std::size_t i = 0; i < 3; ++i) {
            EXPECT_EQ(uneven.q[i], centres[i] / (edge[i + 1] - edge[i]));
        }
        // A vocoder's bands: a third of an octave apart and far narrower.
        const auto narrow = thirds.with_q(R(20));
        EXPECT_EQ(narrow.centre, thirds.centre);
        for (const R q : narrow.q) {
            EXPECT_EQ(q, R(20));
        }
        const auto one = thirds.with_q(4, R(9));
        EXPECT_EQ(one.q[4], R(9));
        EXPECT_EQ(one.q[3], thirds.q[3]);
        EXPECT_EQ(one.q[5], thirds.q[5]);
    }

    TYPED_TEST(bands_in, a_list_at_a_rate_is_cycles_per_sample_within_the_format_s_bounds) {
        using R           = TypeParam;
        const auto thirds = *standard_bands<31>(R(20), R(20000));
        const auto at_48k = at_rate<R>(thirds, 48000);
        ASSERT_TRUE(at_48k.has_value());
        for (std::size_t i = 0; i < 31; ++i) {
            EXPECT_EQ(at_48k->centre[i], thirds.centre[i] / R(48000));
            EXPECT_EQ(at_48k->q[i], thirds.q[i]);
        }
        // The rate in any arithmetic type.
        EXPECT_EQ(at_rate<R>(thirds, 48000.0)->centre, at_48k->centre);
        EXPECT_EQ(at_rate<R>(thirds, 48000.0f)->centre, at_48k->centre);
        EXPECT_EQ(at_rate<R>(thirds, 48000u)->centre, at_48k->centre);
        // The top band, whose label is 20 kHz and whose exact centre is 19,952.6 Hz, is past Nyquist
        // at 32 kHz, at it at twice itself, and under it at 40 kHz and at 44.1 kHz.
        EXPECT_EQ(refusal(at_rate<R>(thirds, 32000)), k_range);
        EXPECT_EQ(refusal(at_rate<R>(thirds, thirds.centre[30] * R(2))), k_range);
        EXPECT_TRUE(at_rate<R>(thirds, 40000).has_value());
        EXPECT_TRUE(at_rate<R>(thirds, 44100).has_value());
        // The same list at the rates a host has: which it can be made at.
        std::printf("[ seam ] 31 third-octave centres from 20 Hz at a rate, %s:", sizeof(R) == 4 ? "float" : "double");
        for (const int rate : {32000, 40000, 44100, 48000, 88200, 96000, 192000, 384000}) {
            std::printf(" %d %s%s", rate, at_rate<R>(thirds, rate).has_value() ? "made" : "refused",
                        rate == 384000 ? "\n" : ",");
        }
        // The top band's exact centre, 19,952.6 Hz, at a rate where it is just past the highest
        // corner the format is designed at.
        const R top = thirds.centre[30];
        EXPECT_EQ(refusal(at_rate<R>(thirds, top / catenae::svf_max_frequency<R> * R(0.999))), k_range);
        EXPECT_TRUE(at_rate<R>(thirds, top / catenae::svf_max_frequency<R> * R(1.001)).has_value());
        // The lowest: 20 Hz at 384 kHz is 5.2e-5 of the rate, under float's lowest corner and over
        // double's.
        EXPECT_EQ(at_rate<R>(thirds, 384000).has_value(), sizeof(R) == 8);
        if (sizeof(R) == 4) {
            EXPECT_EQ(refusal(at_rate<R>(thirds, 384000)), k_range);
        }
        const R bottom = thirds.centre[0];
        EXPECT_EQ(refusal(at_rate<R>(thirds, bottom / catenae::svf_min_frequency<R> * R(1.001))), k_range);
        // A rate that is none.
        EXPECT_EQ(refusal(at_rate<R>(thirds, 0)), k_invalid);
        EXPECT_EQ(refusal(at_rate<R>(thirds, -48000)), k_invalid);
        EXPECT_EQ(refusal(at_rate<R>(thirds, std::numeric_limits<double>::quiet_NaN())), k_invalid);
        EXPECT_EQ(refusal(at_rate<R>(thirds, std::numeric_limits<double>::infinity())), k_invalid);
        // The crossovers of the converted list are the converted crossovers, within a last place
        // or two: either order serves.
        const auto before = crossover_frequencies(thirds);
        const auto after  = crossover_frequencies(*at_48k);
        for (std::size_t i = 0; i < after.size(); ++i) {
            EXPECT_LE(ulps(after[i], static_cast<long double>(before[i]) / 48000.0L), 3.0L);
        }
    }

    // A float list at run time, from numbers the compiler cannot see.
    TEST(bands, a_list_made_at_run_time_is_the_constant_s_bits) {
        volatile float low  = 31.5f;
        volatile float high = 16000.0f;
        const auto     made = standard_bands<10>(static_cast<float>(low), static_cast<float>(high));
        ASSERT_TRUE(made.has_value());
        EXPECT_EQ(made->centre, k_graphic->centre);
        EXPECT_EQ(made->q, k_graphic->q);
        EXPECT_EQ(crossover_frequencies(*made), k_graphic_splits);
        const auto     plain = spaced_bands<24>(static_cast<float>(low), static_cast<float>(high));
        constexpr auto fixed = spaced_bands<24>(31.5f, 16000.0f);
        ASSERT_TRUE(plain.has_value());
        EXPECT_EQ(plain->centre, fixed->centre);
        EXPECT_EQ(plain->q, fixed->q);
    }

} // namespace
