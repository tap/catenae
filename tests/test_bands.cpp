/// @file test_bands.cpp
/// @brief The lists of band centres (include/catenae/bands.h): the standard's centres against its
/// formula and its labels against ISO 266's table, the even spacing and how far it drifts, the
/// caller's own, the Qs, the edges, the change to cycles per sample, and what each refuses.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "catenae/bands.h"
#include "catenae/expected.h"
#include "catenae/frequency.h"
#include "catenae/sample_format.h"
#include "catenae/svf_design.h"
#include "catenae_test/check_trap.h"

namespace {

    using catenae::at_rate;
    using catenae::band_edges;
    using catenae::band_unit;
    using catenae::bands;
    using catenae::crossover_frequencies;
    using catenae::explicit_bands;
    using catenae::normalized_bands;
    using catenae::spaced_bands;
    using catenae::standard_bands;
    using catenae::status;

    /// Whether long double carries more than a double here: it does on x86-64 and not on Arm, where
    /// a double is read against a reference no better than itself.
    constexpr bool k_wide = std::numeric_limits<long double>::digits > std::numeric_limits<double>::digits;

    /// A count as printf takes it on every target.
    unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    template <typename R>
    const char* name_of() {
        return sizeof(R) == sizeof(float) ? "float" : "double";
    }

    /// Whether two values of one type are one value, without `==` (-Wfloat-equal).
    template <typename T>
    constexpr bool same(T a, T b) noexcept {
        return a <= b && a >= b;
    }

    /// Whether two arrays hold the same values.
    template <typename T, std::size_t N>
    bool same(const std::array<T, N>& a, const std::array<T, N>& b) {
        return std::equal(a.begin(), a.end(), b.begin(), [](T x, T y) { return same(x, y); });
    }

    /// A value the compiler cannot fold: the makers are run, not evaluated.
    template <typename T>
    T opaque(T value) noexcept {
        volatile T held = value;
        return held;
    }

    /// The next number of R above x.
    template <typename R>
    R above(R x) {
        return std::nextafter(x, std::numeric_limits<R>::infinity());
    }

    /// Whether `made` was refused with this status.
    template <typename E>
    bool is_refused(const E& made, status why) {
        return !made.has_value() && made.error() == why;
    }

    /// How far `got` stands from `want`, in units of R's last place at `want`.
    template <typename R>
    long double places(R got, long double want) {
        const R near = static_cast<R>(want);
        return std::fabs(static_cast<long double>(got) - want)
               / (static_cast<long double>(above(near)) - static_cast<long double>(near));
    }

    /// 1000 10^(tenths/10): the exact centre of the third-octave band `tenths` places from 1 kHz, and
    /// of the octave band a third as many.
    long double exact_centre(int tenths) {
        return 1000.0L * std::pow(10.0L, static_cast<long double>(tenths) / 10.0L);
    }

    /// What a standard centre is held to. Below half a last place, it is the number of R nearest the
    /// formula. On Arm a double's reference is newlib's `pow`, a few last places from the formula
    /// itself; the centres are the same constants on every target.
    template <typename R>
    constexpr long double k_nearest = (k_wide || std::is_same<R, float>::value) ? 0.4999L : 4.0L;

    /// A row of ISO 266:1997's table 1: a preferred frequency, the calculated one beside it to five
    /// significant figures, and whether the one-octave column is crossed. The one-third-octave column
    /// is crossed at every row. The table's column is headed "Hz or kHz".
    struct preferred_frequency {
        double preferred;
        double calculated;
        bool   is_octave;
    };

    constexpr std::array<preferred_frequency, 30> k_iso_266 = {{
        {1.00, 1.0000, true},  {1.25, 1.2589, false}, {1.60, 1.5849, false}, {2.00, 1.9953, true},
        {2.50, 2.5119, false}, {3.15, 3.1623, false}, {4.00, 3.9811, true},  {5.00, 5.0119, false},
        {6.30, 6.3096, false}, {8.00, 7.9433, true},  {10.0, 10.000, false}, {12.5, 12.589, false},
        {16.0, 15.849, true},  {20.0, 19.953, false}, {25.0, 25.119, false}, {31.5, 31.623, true},
        {40.0, 39.811, false}, {50.0, 50.119, false}, {63.0, 63.096, true},  {80.0, 79.433, false},
        {100., 100.00, false}, {125., 125.89, true},  {160., 158.49, false}, {200., 199.53, false},
        {250., 251.19, true},  {315., 316.23, false}, {400., 398.11, false}, {500., 501.19, true},
        {630., 630.96, false}, {800., 794.33, false},
    }};

    /// How many labels there are from 1 Hz to 100 kHz: the table's 30 rows in hertz and its first 21
    /// in kilohertz.
    constexpr std::size_t k_labels = 51;

    /// Label m, in hertz, m = 0 being 1 Hz.
    double label(std::size_t m) {
        return m < k_iso_266.size() ? k_iso_266[m].preferred : 1000.0 * k_iso_266[m - k_iso_266.size()].preferred;
    }

    /// Whether label m names an octave band. The kilohertz read the rows again from their first.
    bool is_octave_label(std::size_t m) {
        return k_iso_266[m % k_iso_266.size()].is_octave;
    }

    template <typename R>
    class bands_in : public ::testing::Test {};
    using reals = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(bands_in, reals, );


    // --- The list -------------------------------------------------------------------------------

    // @relation(CAT-BANDS-001, scope=function)
    TYPED_TEST(bands_in, AListIsItsCentresAndItsQs) {
        using real_t = TypeParam;
        using list_t = bands<real_t, 31>;
        static_assert(std::is_aggregate<list_t>::value && std::is_trivially_copyable<list_t>::value
                          && std::is_standard_layout<list_t>::value,
                      "a plain aggregate");
        static_assert(sizeof(list_t) == 2 * 31 * sizeof(real_t), "a centre and a Q a band, and nothing else");
        static_assert(std::is_same<typename list_t::real, real_t>::value && list_t::size == 31,
                      "its type and its count");
        static_assert(list_t::unit == band_unit::hertz, "a maker's list is in hertz");
        static_assert(normalized_bands<real_t, 31>::unit == band_unit::cycles_per_sample, "a design's is not");

        const auto thirds = *standard_bands<31>(real_t(20), real_t(20000));
        const auto narrow = thirds.with_q(real_t(20));
        EXPECT_TRUE(same(narrow.centre, thirds.centre));
        for (const real_t q : narrow.q) {
            EXPECT_TRUE(same(q, real_t(20)));
        }
        const auto one = thirds.with_q(4, real_t(9));
        EXPECT_TRUE(same(one.centre, thirds.centre));
        for (std::size_t b = 0; b < 31; ++b) {
            EXPECT_TRUE(same(one.q[b], b == 4 ? real_t(9) : thirds.q[b])) << b;
        }
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(thirds.with_q(30, real_t(9))));
#if CATENAE_CHECKS == CATENAE_CHECKS_AUDIT
        CATENAE_EXPECT_CHECK(catenae::check::index_out_of_range,
                             static_cast<void>(thirds.with_q(opaque(std::size_t{31}), real_t(9))));
#endif
    }


    // --- The standard's centres -----------------------------------------------------------------

    // The graphic equaliser's ten octaves, 31.5 Hz to 16 kHz.
    // @relation(CAT-BANDS-002, scope=function)
    TYPED_TEST(bands_in, TenBandsFrom31Point5To16000AreTheOctaves) {
        using real_t    = TypeParam;
        const auto made = standard_bands<10>(real_t(31.5), real_t(16000));
        ASSERT_TRUE(made.has_value());
        for (std::size_t b = 0; b < 10; ++b) {
            EXPECT_LE(places(made->centre[b], exact_centre(3 * static_cast<int>(b) - 15)), k_nearest<real_t>) << b;
        }
        // The ends are the bands the labels name, and not the labels.
        EXPECT_NEAR(static_cast<double>(made->centre[0]), 31.6227766, 1e-5);
        EXPECT_NEAR(static_cast<double>(made->centre[9]), 15848.9319, 1e-2);
        // The numbers written as they are in the guide: a list in double, its ends no cast.
        static_assert(standard_bands<10>(31.5, 16000.0).has_value(), "in double");
        static_assert(standard_bands<10>(31.5, 16000).has_value(), "its second end the first one's type");
        // Its crossovers are the standard's band edges, 1000 10^((3n + 1.5)/10).
        const auto crossovers = crossover_frequencies(*made);
        for (std::size_t b = 0; b < crossovers.size(); ++b) {
            const long double want = 1000.0L * std::pow(10.0L, (3.0L * static_cast<long double>(b) - 13.5L) / 10.0L);
            EXPECT_LE(places(crossovers[b], want), 2.0L + k_nearest<real_t>) << b;
        }
    }


    // @relation(CAT-BANDS-002, scope=function)
    TYPED_TEST(bands_in, ThirtyOneBandsFrom20To20000AreTheThirdOctaves) {
        using real_t    = TypeParam;
        const auto made = standard_bands<31>(real_t(20), real_t(20000));
        ASSERT_TRUE(made.has_value());
        for (std::size_t b = 0; b < 31; ++b) {
            EXPECT_LE(places(made->centre[b], exact_centre(static_cast<int>(b) - 17)), k_nearest<real_t>) << b;
        }
        EXPECT_TRUE(same(made->centre[17], real_t(1000)));
    }


    /// The Q of a band as wide as its spacing, a ratio of 10^(decades): the centre over the width
    /// between the geometric means, 1 / (r^(1/2) - r^(-1/2)) at ratio r.
    long double spacing_q(long double decades) {
        return 1.0L / (std::pow(10.0L, 0.5L * decades) - std::pow(10.0L, -0.5L * decades));
    }

    /// The furthest of the standard's series from the formulas.
    struct furthest_series {
        long double centre = 0.0L; ///< a centre, in last places
        long double q      = 0.0L; ///< a Q, as a part of itself
    };

    /// Every series of N bands the labels name, each centre and each Q against its formula: how many,
    /// and the furthest in `worst`.
    template <typename R, std::size_t N>
    std::size_t every_series(furthest_series& worst) {
        std::size_t made   = 0;
        const auto  series = [&](std::size_t first, std::size_t step) {
            const auto list =
                standard_bands<N>(static_cast<R>(label(first)), static_cast<R>(label(first + step * (N - 1))));
            if (!list.has_value()) {
                EXPECT_TRUE(is_refused(list, status::invalid_argument));
                return false;
            }
            ++made;
            const long double q = spacing_q(step == 1 ? 0.1L : 0.3L);
            for (std::size_t b = 0; b < N; ++b) {
                worst.centre = std::max(worst.centre,
                                         places(list->centre[b], exact_centre(static_cast<int>(first + step * b) - 30)));
                worst.q      = std::max(worst.q, std::fabs(static_cast<long double>(list->q[b]) / q - 1.0L));
            }
            return true;
        };
        for (std::size_t first = 0; first + (N - 1) < k_labels; ++first) {
            EXPECT_TRUE(series(first, 1)) << N << " third-octaves from " << label(first);
        }
        for (std::size_t first = 0; first + 3 * (N - 1) < k_labels; ++first) {
            EXPECT_EQ(series(first, 3), is_octave_label(first)) << N << " octaves from " << label(first);
        }
        return made;
    }

    template <typename R, std::size_t... I>
    std::size_t every_count(furthest_series& worst, std::index_sequence<I...> /*2 bands to 51*/) {
        return (every_series<R, I + 2>(worst) + ...);
    }

    // @relation(CAT-BANDS-002, CAT-BANDS-004, CAT-BANDS-008, scope=function)
    TYPED_TEST(bands_in, EverySeriesTheLabelsNameIsTheFormulas) {
        using real_t = TypeParam;
        furthest_series   worst;
        const std::size_t series = every_count<real_t>(worst, std::make_index_sequence<k_labels - 1>{});
        // Two of 51 labels are a third-octave series' ends, and two of the 17 that name octaves an
        // octave series'.
        EXPECT_EQ(series, 51u * 50u / 2u + 17u * 16u / 2u);
        EXPECT_LE(worst.centre, k_nearest<real_t>);
        // Where long double is double the spacing's own Q is a few roundings off.
        EXPECT_LE(worst.q, sizeof(real_t) == sizeof(float) ? 1.2e-6L : k_wide ? 2e-15L : 4e-15L);
        std::printf("[ measured ] bands: %lu standard series in %s, each centre within %.4f of a last place and each Q "
                    "within %.3g of the spacing's\n",
                    count(series), name_of<real_t>(), static_cast<double>(worst.centre), static_cast<double>(worst.q));
    }


    // --- The labels -----------------------------------------------------------------------------

    // @relation(CAT-BANDS-003, scope=function)
    TYPED_TEST(bands_in, TheLabelsAreIso266sPreferredFrequencies) {
        using real_t    = TypeParam;
        double furthest = 0.0;
        for (std::size_t m = 0; m < k_labels; ++m) {
            // The band the label names, read at one end of a pair.
            const bool        is_last = m + 1 == k_labels;
            const std::size_t first   = is_last ? m - 1 : m;
            const auto        pair =
                standard_bands<2>(static_cast<real_t>(label(first)), static_cast<real_t>(label(first + 1)));
            ASSERT_TRUE(pair.has_value()) << label(m);
            const double exact = static_cast<double>(pair->centre[is_last ? 1 : 0]);

            // Its centre is the table's calculated frequency, at that frequency's five figures.
            const std::size_t row        = m % k_iso_266.size();
            const double      kilo       = m < k_iso_266.size() ? 1.0 : 1000.0;
            const double      calculated = kilo * k_iso_266[row].calculated;
            const double      fifth      = std::pow(10.0, std::floor(std::log10(1.0001 * calculated)) - 4.0);
            EXPECT_LE(std::fabs(exact - calculated), 0.501 * fifth) << label(m);

            furthest = std::max(furthest, std::fabs(label(m) - exact) / exact);
        }
        // 1.6, whose centre is 1.5849, is the furthest from what it names.
        EXPECT_NEAR(100.0 * furthest, 0.953, 0.0005);
        std::printf("[ measured ] bands: a label in %s stands within %.4f %% of its centre\n", name_of<real_t>(),
                    100.0 * furthest);
    }


    // @relation(CAT-BANDS-003, scope=function)
    TYPED_TEST(bands_in, ALabelIsExact) {
        using real_t = TypeParam;
        for (std::size_t m = 0; m + 1 < k_labels; ++m) {
            const real_t low  = static_cast<real_t>(label(m));
            const real_t high = static_cast<real_t>(label(m + 1));
            EXPECT_TRUE(is_refused(standard_bands<2>(above(low), high), status::invalid_argument)) << label(m);
            EXPECT_TRUE(is_refused(standard_bands<2>(low, above(high)), status::invalid_argument)) << label(m);
        }
        // Near numbers that are no labels, and the exact centre, which is not its own.
        EXPECT_TRUE(is_refused(standard_bands<10>(real_t(32), real_t(16000)), status::invalid_argument));
        EXPECT_TRUE(is_refused(standard_bands<2>(real_t(31.5), real_t(64)), status::invalid_argument));
        EXPECT_TRUE(is_refused(standard_bands<10>(real_t(31.6227766), real_t(16000)), status::invalid_argument));
        EXPECT_TRUE(is_refused(standard_bands<10>(real_t(31.5), real_t(15848.9319)), status::invalid_argument));
        // The next label either way, which ISO 266 has and this list does not reach.
        EXPECT_TRUE(is_refused(standard_bands<2>(real_t(0.8), real_t(1)), status::invalid_argument));
        EXPECT_TRUE(is_refused(standard_bands<2>(real_t(100000), real_t(125000)), status::invalid_argument));
    }


    // @relation(CAT-BANDS-004, scope=function)
    TYPED_TEST(bands_in, ACountAndEndsThatAreNoSeriesAreRefused) {
        using real_t             = TypeParam;
        constexpr status refused = status::invalid_argument;
        const real_t     nan     = std::numeric_limits<real_t>::quiet_NaN();
        const real_t     inf     = std::numeric_limits<real_t>::infinity();
        // One band too few and one too many.
        EXPECT_TRUE(is_refused(standard_bands<9>(real_t(31.5), real_t(16000)), refused));
        EXPECT_TRUE(is_refused(standard_bands<11>(real_t(31.5), real_t(16000)), refused));
        EXPECT_TRUE(is_refused(standard_bands<30>(real_t(20), real_t(20000)), refused));
        EXPECT_TRUE(is_refused(standard_bands<32>(real_t(20), real_t(20000)), refused));
        // Octaves apart, and 20 no octave band's label; from 16 they are.
        EXPECT_TRUE(is_refused(standard_bands<4>(real_t(20), real_t(160)), refused));
        EXPECT_TRUE(standard_bands<4>(real_t(16), real_t(125)).has_value());
        // Fifteen two thirds of an octave apart, whose centres explicit_bands() takes.
        EXPECT_TRUE(is_refused(standard_bands<15>(real_t(25), real_t(16000)), refused));
        // The wrong way round, one label twice, and no labels at all.
        EXPECT_TRUE(is_refused(standard_bands<10>(real_t(16000), real_t(31.5)), refused));
        EXPECT_TRUE(is_refused(standard_bands<2>(real_t(1000), real_t(1000)), refused));
        EXPECT_TRUE(is_refused(standard_bands<10>(nan, real_t(16000)), refused));
        EXPECT_TRUE(is_refused(standard_bands<10>(real_t(31.5), nan), refused));
        EXPECT_TRUE(is_refused(standard_bands<10>(real_t(31.5), inf), refused));
        EXPECT_TRUE(is_refused(standard_bands<10>(real_t(-31.5), real_t(16000)), refused));
        EXPECT_TRUE(is_refused(standard_bands<10>(real_t(0), real_t(16000)), refused));
    }


    // --- An even spacing ------------------------------------------------------------------------

    /// How far a spaced list stands from low (high / low)^(b / (N - 1)).
    struct drift {
        double places; ///< the furthest centre, in last places
        double part;   ///< the furthest centre, as a part of itself
    };

    template <std::size_t N, typename R>
    drift spaced(R low, R high) {
        const auto made = spaced_bands<N>(opaque(low), opaque(high));
        EXPECT_TRUE(made.has_value());
        if (!made.has_value()) {
            return {0.0, 0.0};
        }
        EXPECT_TRUE(same(made->centre[0], low));
        EXPECT_TRUE(same(made->centre[N - 1], high));
        long double furthest = 0.0L;
        long double part     = 0.0L;
        for (std::size_t b = 0; b < N; ++b) {
            const long double want = static_cast<long double>(low)
                                     * std::pow(static_cast<long double>(high) / static_cast<long double>(low),
                                                static_cast<long double>(b) / static_cast<long double>(N - 1));
            furthest = std::max(furthest, places(made->centre[b], want));
            part     = std::max(part, std::fabs(static_cast<long double>(made->centre[b]) - want) / want);
            EXPECT_TRUE(b == 0 || made->centre[b - 1] < made->centre[b]) << b;
        }
        std::printf("[ limit ] bands: %3lu spaced in %-6s from %g to %g: %.2f last places, %.3g of the centre\n",
                    count(N), name_of<R>(), static_cast<double>(low), static_cast<double>(high),
                    static_cast<double>(furthest), static_cast<double>(part));
        return {static_cast<double>(furthest), static_cast<double>(part)};
    }

    /// The twelve lists the limit is stated over, and what each drifts by.
    template <typename R>
    std::array<drift, 12> every_spacing() {
        return {{spaced<2>(R(100), R(8000)), spaced<3>(R(100), R(8000)), spaced<4>(R(80), R(12000)),
                 spaced<7>(R(33.3), R(17777.7)), spaced<10>(R(31.5), R(16000)), spaced<16>(R(20), R(20000)),
                 spaced<24>(R(100), R(8000)), spaced<31>(R(20), R(20000)), spaced<64>(R(20), R(20000)),
                 spaced<5>(R(1000), R(1001)), spaced<33>(R(0.001), R(1.0e6)), spaced<200>(R(20), R(20000))}};
    }

    // @relation(CAT-BANDS-005, scope=function)
    TYPED_TEST(bands_in, AnyCountIsSpacedFromExactlyOneNumberToExactlyTheOther) {
        using real_t = TypeParam;
        for (const drift& one : every_spacing<real_t>()) {
            EXPECT_LT(one.part, 1e3 * static_cast<double>(std::numeric_limits<real_t>::epsilon()));
        }
        // The same count and ends as the standard's, and other centres: these pass through the ends.
        EXPECT_FALSE(same(spaced_bands<10>(real_t(31.5), real_t(16000))->centre[0],
                          standard_bands<10>(real_t(31.5), real_t(16000))->centre[0]));
    }


    // @relation(CAT-BANDS-006, scope=function)
    TEST(bands, ASpacedListDriftsBetweenItsEnds) {
        const std::array<drift, 12> in_float = every_spacing<float>();
        double                      worst    = 0.0;
        double                      part     = 0.0;
        for (const drift& one : in_float) {
            worst = std::max(worst, one.places);
            part  = std::max(part, one.part);
        }
        std::printf("[ limit ] bands: the furthest of the twelve in float: %.2f last places, %.3g of the centre\n",
                    worst, part);
        // 64 bands from 20 Hz to 20 kHz: 0.004 of a cent.
        EXPECT_NEAR(worst, 34.59, 0.02);
        EXPECT_NEAR(part, 2.34e-6, 0.01e-6);
        // 31 bands over the same range, the eighth list: a longer list than most, and nearer.
        EXPECT_NEAR(in_float[7].places, 3.27, 0.02);

        double furthest = 0.0;
        part            = 0.0;
        for (const drift& one : every_spacing<double>()) {
            furthest = std::max(furthest, one.places);
            part     = std::max(part, one.part);
        }
        std::printf("[ limit ] bands: the furthest of the twelve in double: %.2f last places, %.3g of the centre\n",
                    furthest, part);
        // 200 bands from 20 Hz to 20 kHz; on Arm the reference is itself a double's.
        EXPECT_NEAR(furthest, 80.25, k_wide ? 0.02 : 8.0);
        EXPECT_NEAR(part, 9.6e-15, k_wide ? 0.05e-15 : 1.0e-15);
    }


    // @relation(CAT-BANDS-005, scope=function)
    TYPED_TEST(bands_in, EndsThatCannotBeSpacedAreRefused) {
        using real_t             = TypeParam;
        constexpr status refused = status::invalid_argument;
        const real_t     inf     = std::numeric_limits<real_t>::infinity();
        const real_t     nan     = std::numeric_limits<real_t>::quiet_NaN();
        EXPECT_TRUE(is_refused(spaced_bands<4>(real_t(100), real_t(100)), refused));
        EXPECT_TRUE(is_refused(spaced_bands<4>(real_t(8000), real_t(100)), refused));
        EXPECT_TRUE(is_refused(spaced_bands<4>(real_t(0), real_t(100)), refused));
        EXPECT_TRUE(is_refused(spaced_bands<4>(real_t(-1), real_t(100)), refused));
        EXPECT_TRUE(is_refused(spaced_bands<4>(nan, real_t(100)), refused));
        EXPECT_TRUE(is_refused(spaced_bands<4>(real_t(100), nan), refused));
        EXPECT_TRUE(is_refused(spaced_bands<4>(real_t(100), inf), refused));
        // So near that a band has no width: two numbers side by side hold no band's edges.
        EXPECT_TRUE(is_refused(spaced_bands<2>(real_t(1000), above(real_t(1000))), refused));
        EXPECT_TRUE(is_refused(spaced_bands<3>(real_t(1000), above(real_t(1000))), refused));
        EXPECT_TRUE(is_refused(spaced_bands<64>(real_t(1000), above(real_t(1000))), refused));
        EXPECT_TRUE(spaced_bands<2>(real_t(1000), real_t(1001)).has_value());
        // So far that their ratio is past the format, and the furthest it holds.
        const real_t least = std::numeric_limits<real_t>::min();
        const real_t most  = std::numeric_limits<real_t>::max();
        EXPECT_TRUE(is_refused(spaced_bands<4>(least, most / real_t(4)), refused));
        EXPECT_TRUE(is_refused(spaced_bands<3>(real_t(1), most / real_t(16)), refused))
            << "an outer edge past the format";
        EXPECT_TRUE(spaced_bands<200>(real_t(1), most / real_t(16)).has_value());
        EXPECT_TRUE(is_refused(spaced_bands<3>(least * real_t(64), real_t(1)), refused)) << "or one under it";
        EXPECT_TRUE(spaced_bands<200>(least * real_t(64), real_t(1)).has_value());
    }


    // 64 bands from 1000 to 1000.002 Hz: a float has 32 numbers there, and a double what it needs.
    // @relation(CAT-BANDS-005, scope=function)
    TEST(bands, ANearSpacingIsTheFormatsToHold) {
        EXPECT_TRUE(is_refused(spaced_bands<64>(1000.0f, 1000.002f), status::invalid_argument));
        EXPECT_TRUE(spaced_bands<64>(1000.0, 1000.002).has_value());
    }


    // --- The caller's own -----------------------------------------------------------------------

    // @relation(CAT-BANDS-007, scope=function)
    TYPED_TEST(bands_in, TheCallersCentresAreKeptAndChecked) {
        using real_t                        = TypeParam;
        constexpr status            refused = status::invalid_argument;
        const real_t                inf     = std::numeric_limits<real_t>::infinity();
        const real_t                nan     = std::numeric_limits<real_t>::quiet_NaN();
        const std::array<real_t, 4> centres = {real_t(120), real_t(700), real_t(2400), real_t(9000)};
        const std::array<real_t, 4> qs      = {real_t(0.7), real_t(2), real_t(2), real_t(20)};
        const auto                  made    = explicit_bands(centres);
        const auto                  both    = explicit_bands(centres, qs);
        const std::array<real_t, 1> single  = {real_t(1000)};
        ASSERT_TRUE(made.has_value() && both.has_value());
        EXPECT_TRUE(same(made->centre, centres));
        EXPECT_TRUE(same(both->centre, centres));
        EXPECT_TRUE(same(both->q, qs));
        EXPECT_TRUE(explicit_bands(single, single).has_value()) << "one band, given its Q";

        const real_t                               next = above(real_t(1000));
        const std::array<std::array<real_t, 3>, 9> bad  = {{{real_t(100), real_t(100), real_t(200)},
                                                            {real_t(200), real_t(100), real_t(400)},
                                                            {real_t(100), real_t(400), real_t(200)},
                                                            {real_t(0), real_t(100), real_t(400)},
                                                            {real_t(-5), real_t(100), real_t(400)},
                                                            {real_t(50), nan, real_t(400)},
                                                            {real_t(50), real_t(100), nan},
                                                            {real_t(50), real_t(100), inf},
                                                            {real_t(1000), next, above(next)}}};
        for (std::size_t i = 0; i < bad.size(); ++i) {
            EXPECT_TRUE(is_refused(explicit_bands(bad[i]), refused)) << i;
            EXPECT_TRUE(
                is_refused(explicit_bands(bad[i], std::array<real_t, 3>{real_t(1), real_t(1), real_t(1)}), refused))
                << i;
        }
        for (const real_t q : {real_t(0), real_t(-1), nan, inf}) {
            for (std::size_t b = 0; b < 4; ++b) {
                std::array<real_t, 4> wrong = qs;
                wrong[b]                    = q;
                EXPECT_TRUE(is_refused(explicit_bands(centres, wrong), refused)) << b;
            }
        }
    }


    /// Whether each centre of a list is strictly between its band's edges.
    template <typename R, std::size_t N, band_unit Unit>
    bool is_between_its_edges(const catenae::band_list<R, N, Unit>& list) {
        const std::array<R, N + 1> edge = band_edges(list);
        for (std::size_t b = 0; b < N; ++b) {
            if (!(edge[b] < list.centre[b]) || !(list.centre[b] < edge[b + 1])) {
                return false;
            }
        }
        return true;
    }

    // Three centres side by side ascend, and R can hold no number between one and its edge: either the
    // list is refused or every centre is between its band's edges and every band has a Q. At a rate the
    // same: a list whose quotients meet is refused and not given with a band of no width.
    // @relation(CAT-BANDS-007, CAT-BANDS-008, CAT-BANDS-009, CAT-BANDS-010, scope=function)
    TYPED_TEST(bands_in, AListThatIsMadeHasEveryQ) {
        using real_t            = TypeParam;
        std::size_t made        = 0;
        std::size_t no_quotient = 0;
        for (real_t low = real_t(1000);
             low < real_t(1000) * (real_t(1) + real_t(1000) * std::numeric_limits<real_t>::epsilon());
             low = above(low)) {
            for (std::size_t apart = 1; apart <= 4; ++apart) {
                std::array<real_t, 3> centres{low, low, low};
                for (std::size_t n = 0; n < apart; ++n) {
                    centres[1] = above(centres[1]);
                }
                centres[2] = centres[1];
                for (std::size_t n = 0; n < apart; ++n) {
                    centres[2] = above(centres[2]);
                }
                const auto list = explicit_bands(centres);
                if (list.has_value()) {
                    ++made;
                    for (const real_t q : list->q) {
                        ASSERT_TRUE(std::isfinite(q) && q > real_t(0));
                    }
                    ASSERT_TRUE(is_between_its_edges(*list));
                    const auto here = at_rate<real_t>(*list, 48000);
                    if (here.has_value()) {
                        ASSERT_TRUE(is_between_its_edges(*here));
                    }
                    else {
                        ASSERT_TRUE(is_refused(here, status::invalid_argument));
                        ++no_quotient;
                    }
                }
                else {
                    ASSERT_NE(apart, 4u) << "four last places apart, each band has a width";
                }
            }
        }
        EXPECT_GT(made, 0u);
        EXPECT_GT(no_quotient, 0u);
        // So far below 1 that a mean is the product of two roots, three roundings and not one.
        const real_t tiny = std::numeric_limits<real_t>::min() * real_t(1048576);
        for (real_t low = tiny; low < tiny * (real_t(1) + real_t(1000) * std::numeric_limits<real_t>::epsilon());
             low        = above(low)) {
            const auto list = explicit_bands(std::array<real_t, 3>{low, above(above(low)), above(above(above(low)))});
            ASSERT_TRUE(!list.has_value() || is_between_its_edges(*list));
        }
    }


    // --- The Qs and the edges -------------------------------------------------------------------

    // @relation(CAT-BANDS-008, scope=function)
    TYPED_TEST(bands_in, ABandsQIsItsSpacingsUntilItIsSet) {
        using real_t = TypeParam;
        // The standard's two, which EverySeriesTheLabelsNameIsTheFormulas holds every series to.
        const auto octaves = *standard_bands<10>(real_t(31.5), real_t(16000));
        const auto thirds  = *standard_bands<31>(real_t(20), real_t(20000));
        for (const real_t q : octaves.q) {
            EXPECT_NEAR(static_cast<double>(q), 1.4193, 5e-5);
        }
        for (const real_t q : thirds.q) {
            EXPECT_NEAR(static_cast<double>(q), 4.3334, 5e-5);
        }
        // An uneven list: each band's own neighbours decide.
        const std::array<real_t, 3> centres = {real_t(100), real_t(400), real_t(800)};
        const auto                  uneven  = *explicit_bands(centres);
        const auto                  edge    = band_edges(uneven);
        for (std::size_t b = 0; b < 3; ++b) {
            EXPECT_TRUE(same(uneven.q[b], centres[b] / (edge[b + 1] - edge[b]))) << b;
        }
    }


    /// A list's edges against their definition: the furthest crossover, in last places.
    template <typename R, std::size_t N, band_unit Unit>
    long double edges_of(const catenae::band_list<R, N, Unit>& list) {
        const std::array<R, N + 1> edge     = band_edges(list);
        const std::array<R, N - 1> inner    = crossover_frequencies(list);
        long double                furthest = 0.0L;
        for (std::size_t b = 0; b + 1 < N; ++b) {
            const long double want =
                std::sqrt(static_cast<long double>(list.centre[b]) * static_cast<long double>(list.centre[b + 1]));
            furthest = std::max(furthest, places(inner[b], want));
            EXPECT_TRUE(same(inner[b], edge[b + 1])) << "a crossover is an inner edge";
            EXPECT_LT(list.centre[b], inner[b]);
            EXPECT_LT(inner[b], list.centre[b + 1]);
        }
        // An outer edge mirrors the inner one: the centre squared is the two multiplied.
        const double near  = 4.0 * static_cast<double>(std::numeric_limits<R>::epsilon());
        const double first = static_cast<double>(list.centre[0]);
        const double last  = static_cast<double>(list.centre[N - 1]);
        EXPECT_NEAR((static_cast<double>(edge[0]) / first) * (static_cast<double>(edge[1]) / first), 1.0, near);
        EXPECT_NEAR((static_cast<double>(edge[N - 1]) / last) * (static_cast<double>(edge[N]) / last), 1.0, near);
        return furthest;
    }

    // @relation(CAT-BANDS-009, scope=function)
    TYPED_TEST(bands_in, TheEdgesAreTheGeometricMeans) {
        using real_t         = TypeParam;
        long double furthest = 0.0L;
        furthest             = std::max(furthest, edges_of(*standard_bands<10>(real_t(31.5), real_t(16000))));
        furthest             = std::max(furthest, edges_of(*standard_bands<31>(real_t(20), real_t(20000))));
        furthest             = std::max(furthest, edges_of(*standard_bands<51>(real_t(1), real_t(100000))));
        furthest             = std::max(furthest, edges_of(*spaced_bands<200>(real_t(20), real_t(20000))));
        furthest             = std::max(furthest, edges_of(*spaced_bands<2>(real_t(300), real_t(3000))));
        furthest = std::max(furthest, edges_of(*explicit_bands(std::array<real_t, 4>{real_t(120), real_t(700),
                                                                                     real_t(2400), real_t(9000)})));
        // In cycles per sample, in that unit.
        furthest =
            std::max(furthest, edges_of(*at_rate<real_t>(*standard_bands<10>(real_t(31.5), real_t(16000)), 48000)));
        // At the ends of the format, where two centres multiplied are past it.
        furthest = std::max(furthest, edges_of(*spaced_bands<5>(real_t(1.0e25), real_t(1.0e30))) * 1.25L / 3.0L);
        furthest = std::max(furthest, edges_of(*spaced_bands<5>(real_t(1.0e-30), real_t(1.0e-25))) * 1.25L / 3.0L);
        // Pairs of centres from 1 Hz to 100 kHz.
        std::uint32_t seed = 1;
        const auto    next = [&seed]() {
            seed = (seed * 1664525u) + 1013904223u;
            return real_t(1) + static_cast<real_t>(seed >> 12u) * real_t(0.095);
        };
        for (int i = 0; i < 20000; ++i) {
            const real_t a    = next();
            const real_t b    = next();
            const auto   pair = explicit_bands(std::array<real_t, 2>{std::min(a, b), std::max(a, b)});
            if (pair.has_value()) {
                furthest = std::max(furthest, edges_of(*pair));
            }
        }
        EXPECT_LE(furthest, k_wide || sizeof(real_t) == sizeof(float) ? 1.25L : 2.5L);
        std::printf("[ measured ] bands: a crossover's frequency in %s within %.4f of a last place\n",
                    name_of<real_t>(), static_cast<double>(furthest));
    }


    // --- At a rate ------------------------------------------------------------------------------

    // @relation(CAT-BANDS-010, scope=function)
    TYPED_TEST(bands_in, AListAtARateIsCyclesPerSample) {
        using real_t      = TypeParam;
        const auto thirds = *standard_bands<31>(real_t(20), real_t(20000));
        const auto at_48k = at_rate<real_t>(thirds, 48000);
        ASSERT_TRUE(at_48k.has_value());
        static_assert(std::is_same<std::decay_t<decltype(*at_48k)>, normalized_bands<real_t, 31>>::value,
                      "in the other unit");
        for (std::size_t b = 0; b < 31; ++b) {
            EXPECT_TRUE(same(at_48k->centre[b], catenae::cycles_per_sample(thirds.centre[b], 48000))) << b;
        }
        EXPECT_TRUE(same(at_48k->q, thirds.q));
        // The rate as a host has it.
        EXPECT_TRUE(same(at_rate<real_t>(thirds, opaque(48000.0))->centre, at_48k->centre));
        EXPECT_TRUE(same(at_rate<real_t>(thirds, opaque(48000.0f))->centre, at_48k->centre));
        EXPECT_TRUE(same(at_rate<real_t>(thirds, opaque(48000u))->centre, at_48k->centre));
    }


    // @relation(CAT-BANDS-010, scope=function)
    TYPED_TEST(bands_in, ACentreNoSectionIsDesignedAtIsRefused) {
        using real_t                  = TypeParam;
        constexpr status out_of_range = status::out_of_range;
        const auto       thirds       = *standard_bands<31>(real_t(20), real_t(20000));
        const real_t     top          = thirds.centre[30];
        const real_t     bottom       = thirds.centre[0];
        // The top band is named 20 kHz and is at 19,952.6 Hz: past Nyquist at 32 kHz, at it at twice
        // itself, and under it at 40 kHz.
        EXPECT_TRUE(is_refused(at_rate<real_t>(thirds, 32000), out_of_range));
        EXPECT_TRUE(is_refused(at_rate<real_t>(thirds, top * real_t(2)), out_of_range));
        EXPECT_TRUE(at_rate<real_t>(thirds, 40000).has_value());
        EXPECT_TRUE(at_rate<real_t>(thirds, 44100).has_value());
        // Either side of the format's highest corner, and of its lowest.
        EXPECT_TRUE(is_refused(at_rate<real_t>(thirds, top / catenae::svf_max_frequency<real_t> * real_t(0.999)),
                               out_of_range));
        EXPECT_TRUE(at_rate<real_t>(thirds, top / catenae::svf_max_frequency<real_t> * real_t(1.001)).has_value());
        EXPECT_TRUE(is_refused(at_rate<real_t>(thirds, bottom / catenae::svf_min_frequency<real_t> * real_t(1.001)),
                               out_of_range));
        EXPECT_TRUE(at_rate<real_t>(thirds, bottom / catenae::svf_min_frequency<real_t> * real_t(0.999)).has_value());
        // 20 Hz at 384 kHz is under float's lowest corner and over double's.
        EXPECT_EQ(at_rate<real_t>(thirds, 384000).has_value(), sizeof(real_t) == sizeof(double));
        // A rate so small that the quotient is past the format is past Nyquist too.
        EXPECT_TRUE(is_refused(at_rate<real_t>(thirds, std::numeric_limits<real_t>::min()), out_of_range));
        // No rate at all, one past the list's type among them.
        constexpr status no_rate = status::invalid_argument;
        EXPECT_TRUE(is_refused(at_rate<real_t>(thirds, 0), no_rate));
        EXPECT_TRUE(is_refused(at_rate<real_t>(thirds, -48000), no_rate));
        EXPECT_TRUE(is_refused(at_rate<real_t>(thirds, std::numeric_limits<double>::quiet_NaN()), no_rate));
        EXPECT_TRUE(is_refused(at_rate<real_t>(thirds, std::numeric_limits<double>::infinity()), no_rate));
        EXPECT_TRUE(is_refused(at_rate<real_t>(thirds, -std::numeric_limits<float>::infinity()), no_rate));
        EXPECT_TRUE(is_refused(at_rate<real_t>(thirds, std::numeric_limits<float>::quiet_NaN()), no_rate));
        EXPECT_TRUE(is_refused(at_rate<real_t>(thirds, opaque(1.0e300)),
                               sizeof(real_t) == sizeof(float) ? no_rate : out_of_range));
    }


    // Each end of a format's corners is one of them, and the next number past it is not.
    // @relation(CAT-BANDS-010, scope=function)
    TYPED_TEST(bands_in, AFormatsFirstAndLastCornersAreTaken) {
        using real_t       = TypeParam;
        const real_t first = catenae::svf_min_frequency<real_t>;
        const real_t last  = catenae::svf_max_frequency<real_t>;
        const auto   list  = [](real_t low, real_t high) {
            return at_rate<real_t>(*explicit_bands(std::array<real_t, 2>{low, high}), 1);
        };
        EXPECT_TRUE(list(first, last).has_value());
        EXPECT_TRUE(is_refused(list(std::nextafter(first, real_t(0)), last), status::out_of_range));
        EXPECT_TRUE(is_refused(list(first, above(last)), status::out_of_range));
    }


    // A fixed-point stage's list is in float and its corners stop at 0.49.
    // @relation(CAT-BANDS-010, scope=function)
    TEST(bands, AFixedPointStagesListIsInFloat) {
        const auto top = *explicit_bands(std::array<float, 2>{1000.0f, 23760.0f});
        EXPECT_TRUE(at_rate<float>(top, 48000).has_value());
        EXPECT_TRUE(is_refused(at_rate<catenae::q15>(top, 48000), status::out_of_range));
        EXPECT_TRUE(is_refused(at_rate<catenae::q31>(top, 48000), status::out_of_range));
        EXPECT_TRUE(is_refused(at_rate<catenae::q4_27>(top, 48000), status::out_of_range));
        const auto under = *explicit_bands(std::array<float, 2>{1000.0f, 23500.0f});
        const auto made  = at_rate<catenae::q4_27>(under, 48000);
        ASSERT_TRUE(made.has_value());
        EXPECT_TRUE(same(made->centre, at_rate<float>(under, 48000)->centre));
    }


    // --- Units and constants --------------------------------------------------------------------

    // @relation(CAT-BANDS-011, scope=function)
    TEST(bands, HertzAndCyclesPerSampleAreTwoTypes) {
        static_assert(!std::is_convertible<bands<float, 4>, normalized_bands<float, 4>>::value
                          && !std::is_convertible<normalized_bands<float, 4>, bands<float, 4>>::value,
                      "neither is given for the other");
        static_assert(!std::is_constructible<normalized_bands<float, 4>, bands<float, 4>>::value
                          && !std::is_assignable<normalized_bands<float, 4>&, bands<float, 4>>::value,
                      "nor made or set from it");
        SUCCEED();
    }


    // The makers' answers as constants, a refusal among them, and the lists long enough that a
    // power of a coarse root would pass the format.
    constexpr auto k_octaves    = standard_bands<10>(31.5f, 16000.0f);
    constexpr auto k_at_48k     = at_rate<float>(*k_octaves, 48000);
    constexpr auto k_crossovers = crossover_frequencies(*k_at_48k);
    constexpr auto k_edges      = band_edges(*k_at_48k);
    constexpr auto k_thirds     = standard_bands<31>(20.0, 20000.0);
    constexpr auto k_spaced     = spaced_bands<31>(20.0f, 20000.0f);
    constexpr auto k_long       = spaced_bands<200>(20.0f, 20000.0f);
    constexpr auto k_far        = spaced_bands<200>(1.0f, 1.0e30f);
    constexpr auto k_own        = explicit_bands(std::array<double, 3>{100.0, 400.0, 800.0});
    constexpr auto k_narrow     = k_own->with_q(20.0).with_q(1, 9.0);
    static_assert(k_octaves.has_value() && k_at_48k.has_value() && k_thirds.has_value() && k_spaced.has_value()
                      && k_long.has_value() && k_far.has_value() && k_own.has_value(),
                  "each maker's list is a constant");
    static_assert(k_crossovers.size() == 9 && k_edges.size() == 11, "N - 1 crossovers and N + 1 edges");
    static_assert(same(k_narrow.q[0], 20.0) && same(k_narrow.q[1], 9.0), "with its Qs set");
    static_assert(!standard_bands<9>(31.5, 16000.0).has_value(), "a refusal is a constant");
    static_assert(!spaced_bands<4>(1.0e-30f, 1.0e30f).has_value(), "of a ratio past the format too");
    static_assert(!spaced_bands<3>(1.0f, 3.0e38f).has_value(), "and of an edge past it");
    static_assert(!explicit_bands(std::array<float, 2>{1e-45f, 1e38f}).has_value()
                      && !explicit_bands(std::array<float, 2>{0x1.483946p79f, 0x1.b978dep111f}).has_value()
                      && !explicit_bands(std::array<double, 2>{0x1p-1074, 0x1p1000}).has_value(),
                  "of centres whose ratio, or its product, is past the format");
    static_assert(!at_rate<float>(*k_octaves, 0).has_value(), "and of a rate");
    static_assert(noexcept(standard_bands<10>(31.5f, 16000.0f)) && noexcept(spaced_bands<31>(20.0f, 20000.0f))
                      && noexcept(explicit_bands(k_own->centre)) && noexcept(explicit_bands(k_own->centre, k_own->q))
                      && noexcept(at_rate<float>(*k_octaves, 48000)) && noexcept(crossover_frequencies(*k_at_48k))
                      && noexcept(band_edges(*k_at_48k)) && noexcept(k_own->with_q(20.0))
                      && noexcept(k_own->with_q(1, 9.0)),
                  "no function of a list can throw");

    // @relation(CAT-BANDS-012, scope=function)
    TEST(bands, AListMadeAtRunTimeIsTheConstantsBits) {
        const auto made = standard_bands<10>(opaque(31.5f), opaque(16000.0f));
        ASSERT_TRUE(made.has_value());
        EXPECT_TRUE(same(made->centre, k_octaves->centre));
        EXPECT_TRUE(same(made->q, k_octaves->q));
        const auto here = at_rate<float>(*made, opaque(48000));
        ASSERT_TRUE(here.has_value());
        EXPECT_TRUE(same(here->centre, k_at_48k->centre));
        EXPECT_TRUE(same(crossover_frequencies(*here), k_crossovers));
        EXPECT_TRUE(same(band_edges(*here), k_edges));
        const auto spaced = spaced_bands<200>(opaque(20.0f), opaque(20000.0f));
        ASSERT_TRUE(spaced.has_value());
        EXPECT_TRUE(same(spaced->centre, k_long->centre));
        EXPECT_TRUE(same(spaced->q, k_long->q));
    }

} // namespace
