/// @file test_crossover_design.cpp
/// @brief The crossover's designs (include/catenae/crossover_design.h): a spec and its default, the
/// words and who may make them, every refusal and its status, a table in a constant and at run time,
/// the latency, the tails and the residue against what the stage does, one set of numbers for a range;
/// and the response the designs make: the bands and their sum against the closed form, the bands'
/// phase, and gains on the bands.
//
// Copyright 2026 Timothy Place
//
// A figure a requirement quotes is printed on a line that opens "[ crossover design ]". On a board
// the sweeps are shorter, and their lines say how many they ran.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/bands.h"
#include "catenae/check.h"
#include "catenae/crossover.h"
#include "catenae/crossover_design.h"
#include "catenae/expected.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "crossover_support.h"
#include "three_bands_tables.h"

namespace {

    using catenae::crossover_max_frequency;
    using catenae::normalized_bands;
    using catenae::status;
    using catenae::svf_min_frequency;
    using catenae::svf_numbers;
    using crossover_support::asked_for;
    using crossover_support::bits_of;
    using crossover_support::closed_form;
    using crossover_support::complex_long;
    using crossover_support::crossover;
    using crossover_support::crossover_design;
    using crossover_support::crossover_spec;
    using crossover_support::decibels;
    using crossover_support::differing;
    using crossover_support::emulated;
    using crossover_support::every_layout;
    using crossover_support::filter_of;
    using crossover_support::fits;
    using crossover_support::hertz_of;
    using crossover_support::layout;
    using crossover_support::name_of;
    using crossover_support::over;
    using crossover_support::pi;
    using crossover_support::pi_long;
    using crossover_support::ramped_crossover_design;
    using crossover_support::rate;
    using crossover_support::redesign;
    using crossover_support::residue_of;
    using crossover_support::rig;
    using crossover_support::sized;
    using crossover_support::spec_of;
    using crossover_support::sum_of;
    using crossover_support::tone_gains;

    template <typename S>
    class crossover_design_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(crossover_design_formats, formats, );

    /// The longest ramp a design takes, 2^24 frames.
    constexpr std::uint32_t longest_ramp = 16777216;

    /// A count as printf takes it on every target.
    unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    /// The next S towards `to`.
    template <typename S>
    S next(S x, S to) {
        return std::nextafter(x, to);
    }

    /// tan(pi f), worked in long double and rounded to S.
    template <typename S>
    S tangent(S f) {
        const long double wide = static_cast<long double>(f);
        return static_cast<S>(wide <= 0.25L ? std::tan(pi_long * wide) : 1.0L / std::tan(pi_long * (0.5L - wide)));
    }

    /// The same by the library's fit, whose argument is a fraction of Nyquist.
    template <typename S>
    S fitted_tangent(S f) {
        return catenae::svf_fit_g(S{2} * f);
    }

    /// The low-pass `svf` makes at `f`: of one section, or of two that are a Butterworth of order 4.
    template <typename S, std::size_t Sections>
    catenae::svf_design<S, Sections> svf_at(S f) {
        const auto made = catenae::svf_design<S, Sections>::from_spec(catenae::svf_spec<S>{}.with_frequency(f));
        EXPECT_TRUE(made.has_value());
        return *made;
    }

    /// Whether what a designer gave is a refusal with this status.
    template <typename E>
    ::testing::AssertionResult refused(const E& made, status why) {
        if (made.has_value()) {
            return ::testing::AssertionFailure() << "it was made";
        }
        return made.error() == why ? ::testing::AssertionSuccess()
                                   : ::testing::AssertionFailure() << catenae::status_words(made.error());
    }

    /// Whether a design's numbers can be used: tails that are counts, the practical one the shorter, a
    /// residue near nothing and a latency.
    ::testing::AssertionResult usable(const svf_numbers& n) {
        const std::size_t most = std::numeric_limits<std::size_t>::max();
        if (n.tail_frames < most && n.practical_tail_frames > 0 && n.practical_tail_frames < n.tail_frames
            && residue_of(n.flush_residue) > 0.0 && residue_of(n.flush_residue) < 1e-20 && n.nominal_latency > 0.0f
            && std::isfinite(n.nominal_latency) && std::isfinite(n.latency_deviation)) {
            return ::testing::AssertionSuccess();
        }
        return ::testing::AssertionFailure()
               << "tails " << n.tail_frames << " and " << n.practical_tail_frames << ", residue "
               << residue_of(n.flush_residue) << ", latency " << n.nominal_latency << " and " << n.latency_deviation;
    }

    /// Whether two sets of numbers are the same bits.
    bool same_numbers(const svf_numbers& a, const svf_numbers& b) {
        return bits_of(a.nominal_latency) == bits_of(b.nominal_latency)
               && bits_of(a.latency_deviation) == bits_of(b.latency_deviation) && a.tail_frames == b.tail_frames
               && a.practical_tail_frames == b.practical_tail_frames
               && bits_of(a.flush_residue) == bits_of(b.flush_residue);
    }

    // --- The spec --------------------------------------------------------------------------------

    template <typename S>
    constexpr crossover_spec<S, 4> k_moved =
        crossover_spec<S, 4>{}.with_frequency({S(0.001), S(0.01), S(0.1)}).with_frequency(1, S(0.02));

    template <typename S, std::size_t Bands>
    constexpr bool is_plain_spec() {
        using spec = crossover_spec<S, Bands>;
        return std::is_aggregate<spec>::value && std::is_trivially_copyable<spec>::value
               && sizeof(spec) == (Bands - 1) * sizeof(S)
               && std::is_same<decltype(spec::frequency), std::array<S, Bands - 1>>::value;
    }

    // @relation(CAT-CROSSOVER-DESIGN-001, scope=function)
    TYPED_TEST(crossover_design_formats, ASpecIsItsFrequencies) {
        using sample = TypeParam;
        over<2, 3, 9, 16>([](auto n) {
            static_assert(is_plain_spec<sample, decltype(n)::value>(),
                          "an aggregate of its frequencies and nothing else");
        });
        static_assert(!(k_moved<sample>.frequency[1] < sample(0.02)), "the setters are constant expressions");
        const std::array<sample, 3> want = {sample(0.001), sample(0.02), sample(0.1)};
        EXPECT_EQ(differing(k_moved<sample>.frequency, want), 0U);
        // Each setter is a copy that moves what it names and leaves the rest, the spec it is called on too.
        const crossover_spec<sample, 4> spec{{sample(0.03), sample(0.04), sample(0.05)}};
        for (std::size_t split = 0; split < 3; ++split) {
            std::array<sample, 3> one = spec.frequency;
            one[split]                = sample(0.2);
            EXPECT_EQ(differing(spec.with_frequency(split, sample(0.2)).frequency, one), 0U) << split;
        }
        EXPECT_EQ(differing(spec.with_frequency(want).frequency, want), 0U);
        if constexpr (catenae::detail::k_audit_level) {
            CATENAE_EXPECT_NO_CHECK(static_cast<void>(spec.with_frequency(2, sample(0.2))));
            for (const std::size_t none : {std::size_t{3}, std::size_t{4}}) {
                CATENAE_EXPECT_CHECK(catenae::check::index_out_of_range,
                                     static_cast<void>(spec.with_frequency(none, sample(0.2))));
            }
        }
        const std::array<sample, 3> kept = {sample(0.03), sample(0.04), sample(0.05)};
        EXPECT_EQ(differing(spec.frequency, kept), 0U);
    }

    /// The default spec of one shape in both forms, where its design is within the configuration's budget.
    template <typename S, std::size_t Bands, std::size_t Order>
    void default_is_made(std::size_t& shapes, std::size_t& longest) {
        if constexpr (fits<S, Bands, Order, redesign::steps>()) {
            SCOPED_TRACE(::testing::Message() << Bands << " bands, order " << Order);
            const auto made = asked_for<crossover<S, 1, Bands, Order, redesign::steps>>({});
            ASSERT_TRUE(made.has_value());
            EXPECT_TRUE(usable(made->design().numbers()));
            ++shapes;
            longest = std::max(longest, made->tail_frames());
        }
        if constexpr (fits<S, Bands, Order, redesign::ramps>()) {
            EXPECT_TRUE((asked_for<crossover<S, 1, Bands, Order>>({}, 480).has_value())) << Bands << ", " << Order;
        }
    }

    // @relation(CAT-CROSSOVER-DESIGN-002, scope=function)
    TYPED_TEST(crossover_design_formats, ADefaultSpecIsMadeAtEveryShape) {
        using sample       = TypeParam;
        const double close = 8.0 * static_cast<double>(std::numeric_limits<sample>::epsilon());
        // N centres from 100 Hz to 10 kHz are 2 / (N - 1) decades apart and cross half way between.
        over<2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16>([close](auto n) {
            constexpr std::size_t               bands = decltype(n)::value;
            const crossover_spec<sample, bands> spec{};
            for (std::size_t s = 0; s + 1 < bands; ++s) {
                const double decades = (2.0 * static_cast<double>(s) + 1.0) / static_cast<double>(bands - 1);
                const double want    = 100.0 * std::pow(10.0, decades) / rate;
                EXPECT_NEAR(static_cast<double>(spec.frequency[s]), want, close * want) << bands << " bands, " << s;
            }
        });
        EXPECT_NEAR(static_cast<double>(crossover_spec<sample, 2>{}.frequency[0]) * rate, 1000.0, 0.001);
        EXPECT_NEAR(static_cast<double>(crossover_spec<sample, 4>{}.frequency[0]) * rate, 215.4, 0.05);
        EXPECT_NEAR(static_cast<double>(crossover_spec<sample, 4>{}.frequency[1]) * rate, 1000.0, 0.001);
        EXPECT_NEAR(static_cast<double>(crossover_spec<sample, 4>{}.frequency[2]) * rate, 4641.6, 0.05);

        std::size_t shapes  = 0;
        std::size_t longest = 0;
        const auto  at      = [&shapes, &longest](auto n) {
            default_is_made<sample, decltype(n)::value, 4>(shapes, longest);
            default_is_made<sample, decltype(n)::value, 8>(shapes, longest);
        };
#if defined(CATENAE_TEST_EMULATED)
        over<2, 9, 16>(at);
        EXPECT_GE(shapes, 5U);
#else
        over<2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16>(at);
        // Every count at order 4; at order 8 every count in float and at least 12 in double.
        EXPECT_GE(shapes, sizeof(sample) == sizeof(float) ? std::size_t{30} : std::size_t{27});
#endif
        std::printf("[ crossover design ] default specs, %s: made at %lu shapes, the longest exact tail %lu frames\n",
                    name_of<sample>(), count(shapes), count(longest));
    }

    /// Whether `from_bands()` takes an L.
    template <typename Spec, typename L, typename = void>
    struct takes_list : std::false_type {};

    template <typename Spec, typename L>
    struct takes_list<Spec, L, std::void_t<decltype(Spec::from_bands(std::declval<const L&>()))>> : std::true_type {};

    template <typename S>
    constexpr normalized_bands<S, 4> k_octaves =
        *catenae::at_rate<S>(*catenae::standard_bands<4>(S(500), S(4000)), S(48000));

    template <typename S>
    constexpr crossover_spec<S, 4> k_from_octaves = crossover_spec<S, 4>::from_bands(k_octaves<S>);

    // @relation(CAT-CROSSOVER-DESIGN-003, scope=function)
    TYPED_TEST(crossover_design_formats, ASpecFromAListCrossesAtTheGeometricMeans) {
        using sample = TypeParam;
        using spec   = crossover_spec<sample, 4>;
        EXPECT_EQ(differing(k_from_octaves<sample>.frequency, catenae::crossover_frequencies(k_octaves<sample>)), 0U);
        for (std::size_t s = 0; s < 3; ++s) {
            const double want = std::sqrt(static_cast<double>(k_octaves<sample>.centre[s])
                                          * static_cast<double>(k_octaves<sample>.centre[s + 1]));
            EXPECT_NEAR(static_cast<double>(k_from_octaves<sample>.frequency[s]), want,
                        4.0 * static_cast<double>(std::numeric_limits<sample>::epsilon()) * want);
        }
        // No Q is read, and nothing is checked: what is wrong with a list is the designer's to refuse.
        const auto no_q = spec::from_bands(k_octaves<sample>.with_q(std::numeric_limits<sample>::quiet_NaN()));
        EXPECT_EQ(differing(no_q.frequency, k_from_octaves<sample>.frequency), 0U);
        const normalized_bands<sample, 4> falling{{sample(0.3), sample(0.2), sample(0.1), sample(0.05)},
                                                  {sample(1), sample(1), sample(1), sample(1)}};
        const normalized_bands<sample, 4> high{{sample(0.1), sample(0.2), sample(0.4), sample(0.7)},
                                               {sample(1), sample(1), sample(1), sample(1)}};
        EXPECT_TRUE(
            refused(crossover_design<sample, 4>::from_spec(spec::from_bands(falling)), status::invalid_argument));
        EXPECT_TRUE(refused(crossover_design<sample, 4>::from_spec(spec::from_bands(high)), status::out_of_range));
        // A list in hertz is another type, and is not taken.
        static_assert(takes_list<spec, normalized_bands<sample, 4>>::value, "a list in cycles per sample");
        static_assert(!takes_list<spec, catenae::bands<sample, 4>>::value, "a list in hertz reached a design");
    }

    // --- The words, and who makes them -----------------------------------------------------------

    /// A design's words beside `svf`'s of the same corners: a two-way split of order 4 is one section of
    /// Q 0.7071 run twice, and one of order 8 the two of a Butterworth of order 4.
    template <typename S, std::size_t Bands>
    void words_are_svfs(const crossover_spec<S, Bands>& spec) {
        const auto four  = filter_of<S, Bands, 4>(spec);
        const auto eight = filter_of<S, Bands, 8>(spec);
        static_assert(std::tuple_size<std::decay_t<decltype(four.words()[0])>>::value == 3, "three at order 4");
        static_assert(std::tuple_size<std::decay_t<decltype(eight.words()[0])>>::value == 5, "five at order 8");
        static_assert(std::tuple_size<typename crossover_design<S, Bands>::words_type>::value == Bands - 1, "each");
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            const S                f   = spec.frequency[s];
            const auto             one = svf_at<S, 1>(f);
            const auto             two = svf_at<S, 2>(f);
            const S                g   = one.rows()[0][0];
            const std::array<S, 3> of4 = {g, one.derived()[0][0], one.derived()[0][1]};
            const std::array<S, 5> of8 = {g, two.derived()[0][0], two.derived()[0][1], two.derived()[1][0],
                                          two.derived()[1][1]};
            // The sharpest pair last: of the two, the one of the smaller k.
            EXPECT_GT(two.rows()[0][1], two.rows()[1][1]);
            EXPECT_EQ(differing(four.words()[s], of4), 0U) << "order 4, crossover " << s;
            EXPECT_EQ(differing(eight.words()[s], of8), 0U) << "order 8, crossover " << s;
            EXPECT_EQ(bits_of(four.g()[s]), bits_of(g));
            EXPECT_EQ(bits_of(eight.g()[s]), bits_of(g));
            EXPECT_NEAR(static_cast<double>(g), static_cast<double>(tangent(f)),
                        4.0 * static_cast<double>(std::numeric_limits<S>::epsilon()) * static_cast<double>(g));
        }
    }

    // @relation(CAT-CROSSOVER-DESIGN-004, scope=function)
    TYPED_TEST(crossover_design_formats, TheWordsAreSvfsOfTheSameCorners) {
        using sample = TypeParam;
        for (const layout which : every_layout) {
            words_are_svfs(spec_of<sample, 3>(which));
            words_are_svfs(spec_of<sample, 8>(which));
        }
        words_are_svfs(
            crossover_spec<sample, 4>{{svf_min_frequency<sample>, sample(0.3), crossover_max_frequency<sample>}});
    }

    template <typename S, std::size_t Bands, std::size_t Order>
    constexpr bool is_made_only_by_its_makers() {
        using design = crossover_design<S, Bands, Order>;
        return !std::is_aggregate<design>::value && !std::is_default_constructible<design>::value
               && !std::is_constructible<design, typename design::words_type, svf_numbers>::value
               && !std::is_constructible<design, typename design::gs_type, svf_numbers>::value
               && !std::is_constructible<design, typename design::spec_type>::value
               && std::is_trivially_copyable<design>::value;
    }

    // @relation(CAT-CROSSOVER-DESIGN-005, scope=function)
    TYPED_TEST(crossover_design_formats, OnlyTheMakersMakeADesign) {
        using sample = TypeParam;
        static_assert(is_made_only_by_its_makers<sample, 2, 4>() && is_made_only_by_its_makers<sample, 5, 8>(),
                      "a class that its two makers alone produce");
        // Every reader reads the numbers held, each its own.
        constexpr svf_numbers             numbers{1.5f, 2.5f, 3000, 200, 1e-25f};
        const crossover_design<sample, 2> design = crossover_design<sample, 2>::from_table({sample(0.1)}, numbers);
        const catenae::stage_latency      latency{1.5f, 2.5f};
        EXPECT_TRUE(same_numbers(design.numbers(), numbers));
        EXPECT_EQ(bits_of(design.latency().nominal), bits_of(latency.nominal));
        EXPECT_EQ(bits_of(design.latency().deviation), bits_of(latency.deviation));
        EXPECT_EQ(design.tail_frames(), 3000U);
        EXPECT_EQ(design.practical_tail_frames(), 200U);
        EXPECT_EQ(bits_of(design.flush_residue()), bits_of(1e-25f));
    }

    // --- What a designer takes and refuses -------------------------------------------------------

    /// The corners of a design of two bands from the lowest S takes to the highest: evenly in the
    /// logarithm, and then in that of the distance to Nyquist, from a tenth of the rate's half below it.
    template <typename S>
    std::vector<S> corners_of_the_range() {
        const int      steps = sized(400, 20);
        const double   low   = static_cast<double>(svf_min_frequency<S>);
        const double   high  = static_cast<double>(crossover_max_frequency<S>);
        std::vector<S> out;
        for (int i = 0; i <= steps; ++i) {
            out.push_back(static_cast<S>(low * std::pow(high / low, static_cast<double>(i) / steps)));
        }
        for (int i = 0; i < steps; ++i) {
            out.push_back(static_cast<S>(0.5 - 0.05 * std::pow((0.5 - high) / 0.05, static_cast<double>(i) / steps)));
        }
        out.front()                          = svf_min_frequency<S>;
        out[static_cast<std::size_t>(steps)] = crossover_max_frequency<S>;
        return out;
    }

    // @relation(CAT-CROSSOVER-DESIGN-006, scope=function)
    TYPED_TEST(crossover_design_formats, EveryCornerOfTheRangeIsTaken) {
        using sample                      = TypeParam;
        const std::vector<sample> corners = corners_of_the_range<sample>();
        EXPECT_EQ(corners.size(), sized<std::size_t>(801, 41));
        double     largest = 0.0;
        const auto at      = [&largest](sample corner, const auto& made) {
            ASSERT_TRUE(made.has_value()) << corner;
            EXPECT_TRUE(usable(made->numbers())) << corner;
            largest = std::max(largest, residue_of(made->flush_residue()));
        };
        for (const sample corner : corners) {
            at(corner, crossover_design<sample, 2, 4>::from_spec({{corner}}));
            at(corner, crossover_design<sample, 2, 8>::from_spec({{corner}}));
        }
        std::printf("[ crossover design ] corners, %s, 2 bands, orders 4 and 8: %lu an order from the lowest to the "
                    "highest, none refused, the largest residue %.2g\n",
                    name_of<sample>(), count(corners.size()), largest);
    }

    template <typename S>
    constexpr bool k_nearest_49 =
        !(crossover_max_frequency<S> < static_cast<S>(0.49)) && !(crossover_max_frequency<S> > static_cast<S>(0.49));

    // @relation(CAT-CROSSOVER-DESIGN-007, scope=function)
    TYPED_TEST(crossover_design_formats, TheHighestCornerIsTakenAndTheNextIsNot) {
        using sample       = TypeParam;
        using design       = crossover_design<sample, 2>;
        using ramped       = ramped_crossover_design<sample, 2, 8>;
        const sample top   = crossover_max_frequency<sample>;
        const sample above = next(top, sample(1));
        static_assert(k_nearest_49<sample>, "the sample nearest 0.49");
        const double said = sizeof(sample) == sizeof(float) ? 0.49000000953674316 : 0.48999999999999999;
        EXPECT_EQ(bits_of(static_cast<double>(top)), bits_of(said));

        const auto made = design::from_spec({{top}});
        ASSERT_TRUE(made.has_value());
        EXPECT_TRUE(design::from_spec({{sample(23520) / sample(48000)}}).has_value());
        EXPECT_TRUE(ramped::from_spec({{top}}, 480).has_value());
        EXPECT_TRUE(refused(design::from_spec({{above}}), status::out_of_range));
        EXPECT_TRUE(refused(ramped::from_spec({{above}}, 480), status::out_of_range));

        // As a table, by whichever tangent: the designer's, one rounded from long double, the fit's.
        constexpr svf_numbers numbers{1.0f, 1.0f, 100, 10, 1e-30f};
        for (const sample g : {made->g()[0], tangent(top), fitted_tangent(top)}) {
            EXPECT_NEAR(static_cast<double>(g), sizeof(sample) == sizeof(float) ? 31.820547 : 31.820515953774, 1e-5);
            CATENAE_EXPECT_NO_CHECK(static_cast<void>(design::from_table({g}, numbers)));
            CATENAE_EXPECT_NO_CHECK(static_cast<void>(ramped::from_table({g}, numbers, 64)));
        }
        for (const sample g : {tangent(above), fitted_tangent(above)}) {
            const typename design::gs_type table = {g};
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design::from_table(table, numbers)));
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                                 static_cast<void>(ramped::from_table(table, numbers, 64)));
        }
        std::printf(
            "[ crossover design ] the highest corner, %s: %.17g is taken, g %.9g by the designer and %.9g by the "
            "fit; %.17g is refused, g %.9g and %.9g\n",
            name_of<sample>(), static_cast<double>(top), static_cast<double>(made->g()[0]),
            static_cast<double>(fitted_tangent(top)), static_cast<double>(above), static_cast<double>(tangent(above)),
            static_cast<double>(fitted_tangent(above)));
    }

    /// That the design, the static crossover and the moving one all refuse three bands at these corners so.
    template <typename S, std::size_t Order>
    void expect_refused(S first, S second, status why) {
        const crossover_spec<S, 3> spec{{first, second}};
        SCOPED_TRACE(::testing::Message() << first << ", " << second << ", order " << Order);
        EXPECT_TRUE(refused(crossover_design<S, 3, Order>::from_spec(spec), why));
        EXPECT_TRUE(refused(crossover<S, 2, 3, Order, redesign::steps>::from_spec(spec), why));
        EXPECT_TRUE(refused(crossover<S, 2, 3, Order, redesign::ramps>::from_spec(spec, 64), why));
    }

    // @relation(CAT-CROSSOVER-DESIGN-008, scope=function)
    TYPED_TEST(crossover_design_formats, EachRefusalHasItsStatus) {
        using sample        = TypeParam;
        const sample nan    = std::numeric_limits<sample>::quiet_NaN();
        const sample inf    = std::numeric_limits<sample>::infinity();
        const sample low    = svf_min_frequency<sample>;
        const sample high   = crossover_max_frequency<sample>;
        const auto   refuse = [](sample first, sample second, status why) {
            expect_refused<sample, 4>(first, second, why);
            expect_refused<sample, 8>(first, second, why);
        };
        // Both ends of the range are taken, beside each other and beside a corner between.
        EXPECT_TRUE((crossover_design<sample, 3>::from_spec({{low, high}}).has_value()));
        EXPECT_TRUE((crossover<sample, 2, 3, 8, redesign::steps>::from_spec({{low, sample(0.1)}}).has_value()));
        // Not finite, wherever it stands and whatever the other is, one out of range among them.
        for (const sample bad : {nan, inf, -inf}) {
            for (const sample other : {sample(0.1), sample(0.6), sample(-0.1), sample(0), nan}) {
                refuse(bad, other, status::invalid_argument);
                refuse(other, bad, status::invalid_argument);
            }
        }
        // Not ascending: falling or alike, in the range and out of it.
        refuse(sample(0.1), sample(0.01), status::invalid_argument);
        refuse(sample(0.1), sample(0.1), status::invalid_argument);
        refuse(sample(0.6), sample(0.1), status::invalid_argument);
        refuse(sample(0.7), sample(0.6), status::invalid_argument);
        refuse(sample(0.1), sample(-0.1), status::invalid_argument);
        refuse(sample(0), sample(0), status::invalid_argument);
        // Out of range: the next S past each end, zero, negative ones, Nyquist and above it.
        refuse(next(low, sample(0)), sample(0.1), status::out_of_range);
        refuse(sample(0), sample(0.1), status::out_of_range);
        refuse(sample(-0.1), sample(0.1), status::out_of_range);
        refuse(sample(-0.2), sample(-0.1), status::out_of_range);
        refuse(sample(0.1), next(high, sample(1)), status::out_of_range);
        refuse(sample(0.1), catenae::svf_max_frequency<sample>, status::out_of_range);
        refuse(sample(0.1), sample(0.5), status::out_of_range);
        refuse(sample(0.6), sample(1.7), status::out_of_range);

        // Each fault at every crossover of five bands, the others sound.
        const std::array<sample, 4> good  = {sample(0.01), sample(0.05), sample(0.1), sample(0.2)};
        const auto                  asked = [&good](std::size_t split, sample bad) {
            return crossover_design<sample, 5>::from_spec(crossover_spec<sample, 5>{good}.with_frequency(split, bad));
        };
        for (std::size_t split = 0; split < good.size(); ++split) {
            EXPECT_TRUE(asked(split, good[split]).has_value()) << split;
            for (const sample bad : {nan, inf, -inf}) {
                EXPECT_TRUE(refused(asked(split, bad), status::invalid_argument)) << bad << " at " << split;
            }
            if (split > 0) { // the one below it again, and one just under that
                EXPECT_TRUE(refused(asked(split, good[split - 1]), status::invalid_argument)) << split;
                EXPECT_TRUE(refused(asked(split, good[split - 1] * sample(0.9)), status::invalid_argument)) << split;
            }
        }
        EXPECT_TRUE(refused(asked(0, sample(0)), status::out_of_range));
        EXPECT_TRUE(refused(asked(3, sample(0.6)), status::out_of_range));
        EXPECT_TRUE(refused(asked(3, sample(1.2)), status::out_of_range)); // its tangent is a g in the range
    }

    // @relation(CAT-CROSSOVER-DESIGN-009, scope=function)
    TYPED_TEST(crossover_design_formats, TwoCornersOfOneWordAreRefused) {
        using sample         = TypeParam;
        const sample at      = sample(0.01);
        const sample above   = next(at, sample(1));
        const sample another = next(above, sample(1));
        ASSERT_LT(at, above);
        // The tangent's argument is one S for the two, so their `g` is one word whatever the tangent.
        ASSERT_EQ(bits_of(static_cast<sample>(pi_long) * at), bits_of(static_cast<sample>(pi_long) * above));
        ASSERT_EQ(bits_of(filter_of<sample, 2, 4>({{at}}).g()[0]), bits_of(filter_of<sample, 2, 4>({{above}}).g()[0]));
        expect_refused<sample, 4>(at, above, status::out_of_range);
        expect_refused<sample, 8>(at, above, status::out_of_range);
        // Two of neighbouring words are made.
        EXPECT_TRUE((crossover_design<sample, 3>::from_spec({{at, next(another, sample(1))}}).has_value()));
        EXPECT_TRUE((crossover_design<sample, 3, 8>::from_spec({{at, next(another, sample(1))}}).has_value()));
    }

    // --- Tables ----------------------------------------------------------------------------------

    /// Numbers that no `g` has, to be carried as they are.
    constexpr svf_numbers k_carried{12.25f, 3.5f, 4000, 300, 1e-27f};

    template <typename S, std::size_t Order>
    constexpr crossover_design<S, 4, Order> k_table =
        crossover_design<S, 4, Order>::from_table({S(0.01), S(0.25), S(2)}, k_carried);

    template <typename S, std::size_t Order>
    constexpr ramped_crossover_design<S, 4, Order> k_ramped_table =
        ramped_crossover_design<S, 4, Order>::from_table({S(0.01), S(0.25), S(2)}, k_carried, 480);

    /// A made design as a table again, in either form, at run time.
    template <typename S, std::size_t Bands, std::size_t Order>
    void table_is_the_design(const crossover_spec<S, Bands>& spec) {
        const auto made   = filter_of<S, Bands, Order>(spec);
        const auto table  = crossover_design<S, Bands, Order>::from_table(made.g(), made.numbers());
        const auto ramped = ramped_crossover_design<S, Bands, Order>::from_table(made.g(), made.numbers(), 77);
        EXPECT_EQ(differing(table.words(), made.words()), 0U) << Bands << " bands, order " << Order;
        EXPECT_EQ(differing(ramped.filter.words(), made.words()), 0U) << Bands << " bands, order " << Order;
        EXPECT_TRUE(same_numbers(table.numbers(), made.numbers()));
        EXPECT_TRUE(same_numbers(ramped.filter.numbers(), made.numbers()));
        EXPECT_EQ(ramped.ramp_frames, 77U);
    }

    // @relation(CAT-CROSSOVER-DESIGN-010, scope=function)
    TYPED_TEST(crossover_design_formats, ATableOfADesignIsTheDesign) {
        using sample = TypeParam;
        for (const layout which : every_layout) {
            table_is_the_design<sample, 2, 4>(spec_of<sample, 2>(which));
            table_is_the_design<sample, 5, 4>(spec_of<sample, 5>(which));
            table_is_the_design<sample, 5, 8>(spec_of<sample, 5>(which));
        }
        table_is_the_design<sample, 3, 8>({{svf_min_frequency<sample>, crossover_max_frequency<sample>}});
        // Constants, whose numbers are their author's and whose words are the run time's.
        static_assert(k_table<sample, 4>.tail_frames() == 4000 && k_ramped_table<sample, 8>.ramp_frames == 480,
                      "constants");
        EXPECT_TRUE(same_numbers((k_table<sample, 4>.numbers()), k_carried));
        EXPECT_TRUE(same_numbers((k_ramped_table<sample, 8>.filter.numbers()), k_carried));
        volatile sample             lowest = sample(0.01);
        const std::array<sample, 3> g      = {lowest, sample(0.25), sample(2)};
        const auto                  four   = crossover_design<sample, 4, 4>::from_table(g, k_carried);
        const auto                  eight  = crossover_design<sample, 4, 8>::from_table(g, k_carried);
        EXPECT_EQ(differing(k_table<sample, 4>.words(), four.words()), 0U);
        EXPECT_EQ(differing(k_table<sample, 8>.words(), eight.words()), 0U);
        EXPECT_EQ(differing(k_ramped_table<sample, 8>.filter.words(), eight.words()), 0U);
        EXPECT_EQ(differing(k_table<sample, 4>.g(), g), 0U);
    }

    /// That a table of four bands reaches the handler in both forms and at both orders.
    template <typename S>
    void expect_rejected(const std::array<S, 3>& g, const svf_numbers& numbers, const char* what) {
        SCOPED_TRACE(what);
        using four  = crossover_design<S, 4, 4>;
        using eight = ramped_crossover_design<S, 4, 8>;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(four::from_table(g, numbers)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(eight::from_table(g, numbers, 64)));
    }

    // @relation(CAT-CROSSOVER-DESIGN-011, scope=function)
    TYPED_TEST(crossover_design_formats, ATableThatFailsReachesTheHandler) {
        using sample      = TypeParam;
        using design      = crossover_design<sample, 4, 4>;
        using ramped      = ramped_crossover_design<sample, 4, 8>;
        using table       = std::array<sample, 3>;
        const sample nan  = std::numeric_limits<sample>::quiet_NaN();
        const sample inf  = std::numeric_limits<sample>::infinity();
        const sample low  = filter_of<sample, 2, 4>({{svf_min_frequency<sample>}}).g()[0];
        const sample high = filter_of<sample, 2, 4>({{crossover_max_frequency<sample>}}).g()[0];
        const table  good = {low, sample(0.25), high};
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(design::from_table(good, k_carried)));
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(ramped::from_table(good, k_carried, longest_ramp)));
        // The lowest g taken stands a part in 34,000 under the lowest corner's.
        const sample least = catenae::detail::k_svf_g_low<sample>;
        EXPECT_NEAR(static_cast<double>((low - least) / low), 2.95e-5, 1e-6);
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(design::from_table({least, sample(0.25), high}, k_carried)));
        for (std::size_t s = 0; s < 3; ++s) {
            for (const sample bad :
                 {nan, inf, -inf, sample(0), sample(-1), high * sample(1.0001), next(least, sample(0))}) {
                table g = good;
                g[s]    = bad;
                expect_rejected<sample>(g, k_carried, "a g of its own");
            }
        }
        expect_rejected<sample>({sample(0.25), sample(0.25), sample(1)}, k_carried, "the second g the first's");
        expect_rejected<sample>({sample(0.1), sample(1), sample(1)}, k_carried, "the third g the second's");
        expect_rejected<sample>({sample(0.25), sample(0.1), sample(1)}, k_carried, "the first two falling");
        expect_rejected<sample>({sample(0.1), sample(1), sample(0.25)}, k_carried, "the last two falling");
        for (const float bad : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                                -std::numeric_limits<float>::infinity()}) {
            expect_rejected<sample>(good, {bad, 1.0f, 100, 10, 0.0f}, "the latency");
            expect_rejected<sample>(good, {1.0f, bad, 100, 10, 0.0f}, "the deviation");
            expect_rejected<sample>(good, {1.0f, 1.0f, 100, 10, bad}, "the residue");
        }
        for (const std::uint32_t frames : {longest_ramp + 1, std::numeric_limits<std::uint32_t>::max()}) {
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                                 static_cast<void>(ramped::from_table(good, k_carried, frames)));
        }
    }

    // --- The moving form's design ----------------------------------------------------------------

    template <typename S, std::size_t Bands, std::size_t Order>
    constexpr bool is_a_filter_and_a_length() {
        using ramped = ramped_crossover_design<S, Bands, Order>;
        using filter = crossover_design<S, Bands, Order>;
        struct both {
            filter        to;
            std::uint32_t frames;
        };
        return std::is_same<decltype(ramped::filter), filter>::value
               && std::is_same<decltype(ramped::ramp_frames), std::uint32_t>::value && sizeof(ramped) == sizeof(both)
               && std::is_trivially_copyable<ramped>::value && !std::is_aggregate<ramped>::value
               && !std::is_default_constructible<ramped>::value
               && std::is_constructible<ramped, filter, std::uint32_t>::value;
    }

    // @relation(CAT-CROSSOVER-DESIGN-013, scope=function)
    TYPED_TEST(crossover_design_formats, TheMovingDesignIsAFilterAndItsLength) {
        using sample = TypeParam;
        using ramped = ramped_crossover_design<sample, 3, 4>;
        static_assert(is_a_filter_and_a_length<sample, 3, 4>() && is_a_filter_and_a_length<sample, 2, 8>(),
                      "and nothing else");
        const auto first  = filter_of<sample, 3, 4>(layout::octave);
        const auto second = filter_of<sample, 3, 4>(layout::third);
        const auto expect = [](const ramped& got, const auto& filter, std::uint32_t frames) {
            EXPECT_EQ(differing(got.filter.words(), filter.words()), 0U) << frames;
            EXPECT_TRUE(same_numbers(got.filter.numbers(), filter.numbers())) << frames;
            EXPECT_EQ(got.ramp_frames, frames);
        };
        for (const std::uint32_t frames : {std::uint32_t{0}, std::uint32_t{480}, longest_ramp}) {
            const ramped braced = {first, frames};
            expect(braced, first, frames);
            const auto made = ramped::from_spec(spec_of<sample, 3>(layout::octave), frames);
            ASSERT_TRUE(made.has_value());
            expect(*made, first, frames);
            expect(ramped::from_table(first.g(), first.numbers(), frames), first, frames);
            expect(braced.with_filter(second), second, frames);
            expect(braced.with_ramp_frames(64), first, 64);
            expect(braced, first, frames);
        }
        constexpr auto moved = k_ramped_table<sample, 4>.with_ramp_frames(0).with_filter(k_table<sample, 4>);
        static_assert(moved.ramp_frames == 0, "the copies are constant expressions");
    }

    // @relation(CAT-CROSSOVER-DESIGN-014, scope=function)
    TYPED_TEST(crossover_design_formats, ARampIsAtMostTwoToTheTwentyFour) {
        using sample                    = TypeParam;
        using ramped                    = ramped_crossover_design<sample, 3>;
        using stage                     = crossover<sample, 1, 3>;
        using spec                      = crossover_spec<sample, 3>;
        const std::array<spec, 5> asked = {spec{}, spec{{sample(0.1), sample(0.01)}}, spec{{sample(0.1), sample(0.5)}},
                                           spec{{std::numeric_limits<sample>::quiet_NaN(), sample(0.1)}},
                                           spec{{sample(0.01), next(sample(0.01), sample(1))}}};
        for (const spec& s : asked) {
            const auto filter = crossover_design<sample, 3>::from_spec(s);
            for (const std::uint32_t frames : {std::uint32_t{0}, std::uint32_t{1}, std::uint32_t{480}, longest_ramp}) {
                const auto made = ramped::from_spec(s, frames);
                const auto held = stage::from_spec(s, frames);
                ASSERT_EQ(made.has_value(), filter.has_value()) << frames;
                ASSERT_EQ(held.has_value(), filter.has_value()) << frames;
                if (filter.has_value()) {
                    EXPECT_EQ(made->ramp_frames, frames);
                    EXPECT_EQ(held->design().ramp_frames, frames);
                }
                else {
                    EXPECT_TRUE(refused(made, filter.error()));
                    EXPECT_TRUE(refused(held, filter.error()));
                }
            }
            for (const std::uint32_t frames : {longest_ramp + 1, std::numeric_limits<std::uint32_t>::max()}) {
                EXPECT_TRUE(refused(ramped::from_spec(s, frames), status::out_of_range));
                EXPECT_TRUE(refused(stage::from_spec(s, frames), status::out_of_range));
            }
        }
    }

    // --- The latency -----------------------------------------------------------------------------

    /// The impulse response of the bands' sum, `frames` frames of it, a buffer at a time.
    template <typename S, std::size_t Bands, std::size_t Order>
    std::vector<double> sum_impulse(const crossover_design<S, Bands, Order>& design, std::size_t frames) {
        constexpr std::size_t                               buffer = 256;
        rig<crossover<S, 1, Bands, Order, redesign::steps>> mine(design);
        std::vector<S>                                      in(buffer, S{0});
        std::vector<S>                                      out(buffer * Bands);
        std::vector<double>                                 h;
        h.reserve(frames);
        in[0] = S{1};
        while (h.size() < frames) {
            const std::size_t n = std::min(buffer, frames - h.size());
            mine.run(in.data(), n, out.data());
            for (std::size_t i = 0; i < n; ++i) {
                h.push_back(static_cast<double>(sum_of<Bands>(out.data() + i * Bands)));
            }
            in[0] = S{0};
        }
        return h;
    }

    /// The `double` design of a design's own `g`: the stage whose response is read to a double's digits.
    template <typename S, std::size_t Bands, std::size_t Order>
    crossover_design<double, Bands, Order> in_double(const crossover_design<S, Bands, Order>& design) {
        std::array<double, Bands - 1> g{};
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            g[s] = static_cast<double>(design.g()[s]);
        }
        return crossover_design<double, Bands, Order>::from_table(g, design.numbers());
    }

    /// The largest departure from `at_dc` of a delay, a function of tan(w / 2), at the card's points:
    /// Nyquist, and each `g` times 2^(j / 4), j from -8 to 8.
    template <typename S, std::size_t Bands, std::size_t Order, typename Delay>
    double departure(const crossover_design<S, Bands, Order>& design, double at_dc, const Delay& delay) {
        double worst = std::fabs(delay(1e7) - at_dc);
        for (const S g : design.g()) {
            for (int j = -8; j <= 8; ++j) {
                worst = std::max(worst, std::fabs(delay(static_cast<double>(g) * std::exp2(0.25 * j)) - at_dc));
            }
        }
        return worst;
    }

    /// A design's stated latency against the delay its stage's sum has, and `said` against both.
    template <typename S, std::size_t Bands, std::size_t Order>
    void latency_is_the_stages(layout which, std::size_t frames, catenae::stage_latency said) {
        const auto   design    = filter_of<S, Bands, Order>(which);
        const auto   h         = sum_impulse(in_double(design), frames);
        const double nominal   = static_cast<double>(design.latency().nominal);
        const double deviation = static_cast<double>(design.latency().deviation);
        const double at_dc     = crossover_support::delay_of(h, 0.0);
        const double most      = departure(design, at_dc, [&h](double t) {
            return crossover_support::delay_of(h, t > 1e6 ? 0.5 : std::atan(t) / pi);
        });
        std::printf("[ crossover design ] latency, %s, %lu bands, order %lu, %s: states %.6f +/- %.6f frames; the "
                    "response's delay at DC %.6f, its largest departure at the card's points %.6f\n",
                    name_of<S>(), count(Bands), count(Order), name_of(which), nominal, deviation, at_dc, most);
        // In float the designer's own rounding is a few parts in a million.
        EXPECT_NEAR(nominal, at_dc, 1e-5 * at_dc);
        EXPECT_NEAR(deviation, most, (sizeof(S) == sizeof(float) ? 5e-5 : 1e-6) * most);
        // Two of a float's steps at 1,058 frames: the figure quoted is one, and a host's tangent may add one.
        EXPECT_NEAR(nominal, static_cast<double>(said.nominal), 2.5e-4);
        EXPECT_NEAR(deviation, static_cast<double>(said.deviation), 1e-5 * deviation);
    }

    // @relation(CAT-CROSSOVER-DESIGN-018, CAT-CROSSOVER-DESIGN-019, scope=function)
    TYPED_TEST(crossover_design_formats, TheLatencyIsTheDelayOfTheStagesSum) {
        using sample = TypeParam;
        latency_is_the_stages<sample, 3, 4>(layout::third, 8192, {43.439770f, 43.253139f});
        if constexpr (!emulated) {
            latency_is_the_stages<sample, 4, 8>(layout::wide, 24000, {1058.339600f, 1055.601f});
        }
    }

    /// The latency a design states against the closed form's delay, at DC and at the card's points.
    template <typename S, std::size_t Order, std::size_t Bands>
    void latency_is_the_closed_forms(const std::vector<double>& hertz) {
        const auto        design = filter_of<S, Bands, Order>(spec_of<S, Bands>(hertz));
        const closed_form exact(design);
        const auto        delay = [&exact](double t) {
            return static_cast<double>(exact.delay_at(static_cast<long double>(t)));
        };
        const double at_dc = delay(0.0);
        const double most  = departure(design, at_dc, delay);
        const double loose = sizeof(S) == sizeof(float) ? 1e-5 : 1e-6;
        EXPECT_NEAR(static_cast<double>(design.latency().nominal), at_dc, loose * at_dc)
            << Bands << " bands from " << hertz.front() << " Hz, order " << Order;
        EXPECT_NEAR(static_cast<double>(design.latency().deviation), most, 4.0 * loose * most)
            << Bands << " bands from " << hertz.front() << " Hz, order " << Order;
    }

    /// `corners` corners drawn from 20 Hz to 23 kHz, evenly in the logarithm, ascending.
    std::vector<double> drawn(crossover_support::noise& source, std::size_t corners) {
        std::vector<double> out(corners);
        for (double& hertz : out) {
            hertz = 20.0 * std::pow(1150.0, 0.5 * (source.next() + 1.0));
        }
        std::sort(out.begin(), out.end());
        return out;
    }

    // @relation(CAT-CROSSOVER-DESIGN-018, CAT-CROSSOVER-DESIGN-019, scope=function)
    TYPED_TEST(crossover_design_formats, TheLatencyIsTheClosedFormsDelay) {
        using sample = TypeParam;
        for (const layout which : every_layout) {
            latency_is_the_closed_forms<sample, 4, 3>(hertz_of(which, 3));
            latency_is_the_closed_forms<sample, 8, 3>(hertz_of(which, 3));
        }
        crossover_support::noise source(104);
        for (int i = 0; i < sized(50, 4); ++i) {
            latency_is_the_closed_forms<sample, 4, 2>(drawn(source, 1));
            latency_is_the_closed_forms<sample, 8, 2>(drawn(source, 1));
            latency_is_the_closed_forms<sample, 4, 8>(drawn(source, 7));
            latency_is_the_closed_forms<sample, 8, 8>(drawn(source, 7));
        }
    }

    // The example's table, which the generator writes, against the design its spec makes on this host,
    // whose tangent may round a `g` to the next float: that moves the numbers in their last digits and a
    // tail, a count of frames, by one.
    // @relation(CAT-CROSSOVER-DESIGN-013, scope=function)
    TEST(crossover_design, TheExamplesTableIsWhatItsSpecMakes) {
        const auto made = crossover_design<float, 3, 4>::from_spec(example::three_bands_spec);
        ASSERT_TRUE(made.has_value());
        const auto g = made->g();
        for (std::size_t s = 0; s < g.size(); ++s) {
            const float table = example::three_bands_g[s];
            EXPECT_GE(g[s], std::nextafter(table, 0.0f)) << s;
            EXPECT_LE(g[s], std::nextafter(table, 1.0f)) << s;
        }
        const auto near = [](float a, float b) {
            const double most = std::fabs(static_cast<double>(a));
            EXPECT_NEAR(static_cast<double>(a), static_cast<double>(b), 1e-3 * most);
        };
        const auto near_frames = [](std::size_t a, std::size_t b) {
            EXPECT_NEAR(static_cast<double>(a), static_cast<double>(b), std::max(1.0, 1e-3 * static_cast<double>(a)));
        };
        const svf_numbers& rom = example::three_bands_design.numbers();
        const svf_numbers& now = made->numbers();
        near(rom.nominal_latency, now.nominal_latency);
        near(rom.latency_deviation, now.latency_deviation);
        near(rom.flush_residue, now.flush_residue);
        near_frames(rom.tail_frames, now.tail_frames);
        near_frames(rom.practical_tail_frames, now.practical_tail_frames);
        EXPECT_EQ(example::three_bands_ramped.ramp_frames, 480U);
        EXPECT_EQ(example::three_bands_ramped.filter.g(), example::three_bands_g);
    }

    // What a float image holds and computes in, by type; that it links no software double is the link
    // gate's (link_gate.CrossoverImageHasNoSoftwareDouble).
    // @relation(CAT-CROSSOVER-DESIGN-017, CAT-CROSSOVER-030, scope=function)
    TEST(crossover_design, AFloatCrossoverIsFloatThroughout) {
        using design = crossover_design<float, 4, 8>;
        using ramps  = crossover<float, 2, 4, 8>;
        using steps  = crossover<float, 2, 4, 8, redesign::steps>;
        static_assert(std::is_same<crossover_spec<float, 4>::real, float>::value, "a float spec");
        static_assert(std::is_same<design::real, float>::value, "a float designer");
        static_assert(std::is_same<decltype(crossover_max_frequency<float>), const float>::value, "a float bound");
        static_assert(sizeof(design) - (3 * 5 * sizeof(float) + sizeof(svf_numbers)) < alignof(svf_numbers),
                      "float words, the numbers and their padding");
        static_assert(sizeof(steps::state) == 2 * 2 * 25 * sizeof(float), "25 sections a channel, in float");
        static_assert(sizeof(ramps::state) == sizeof(steps::state) + 3 * 3 * sizeof(float) + sizeof(std::uint32_t),
                      "and a goal, a step and a floor a crossover, in float");
        const auto made = design::from_spec(crossover_spec<float, 4>{});
        ASSERT_TRUE(made.has_value());
        EXPECT_GT(made->g()[0], 0.0f);
    }

    // --- The tails and the residue ---------------------------------------------------------------

    /// How a crossover is excited before its tail.
    enum class excited : std::uint8_t { by_a_square, by_its_memory };

    /// The largest value of any band in the 512 frames after a crossover has run its exact tail of zero
    /// input, over the residue it states: from a square wave at full scale, or from a memory near the
    /// largest S holds, at which the sections still have room to feed one another.
    template <typename Stage>
    double after_the_tail(layout which, excited how, std::size_t& longest) {
        using form                  = crossover_support::shape_of<Stage>;
        using sample                = typename form::sample;
        constexpr std::size_t bands = form::bands;
        rig<Stage>            mine(filter_of<sample, bands, form::order>(which));
        if (how == excited::by_a_square) {
            for (int half = 0; half < 128; ++half) {
                mine.hold(half % 2 == 0 ? sample{1} : sample{-1}, 32);
            }
        }
        else {
            const sample big = std::numeric_limits<sample>::max() / sample(16777216);
            std::size_t  i   = 0;
            for (sample& value : mine.st.ic[0]) {
                value = static_cast<sample>(std::cos(0.7 * static_cast<double>(i))) * big;
                ++i;
            }
        }
        mine.hold(sample{0}, mine.stage.tail_frames());
        longest           = std::max(longest, mine.stage.tail_frames());
        const auto   left = mine.run(std::vector<sample>(512, sample{0}));
        const double most = residue_of(mine.stage.flush_residue());
        double       top  = 0.0;
        for (const sample value : left) {
            const double v = std::fabs(static_cast<double>(value));
            top            = std::max(top, std::isfinite(v) ? v / most : std::numeric_limits<double>::infinity());
        }
        return top;
    }

    // @relation(CAT-CROSSOVER-DESIGN-020, scope=function)
    TYPED_TEST(crossover_design_formats, AfterTheExactTailEveryBandIsWithinTheResidue) {
        using sample = TypeParam;
        for (const bool on : {true, false}) {
            if (catenae::detail::k_audit_level && on != (CATENAE_FLUSH_TO_ZERO != 0)) {
                continue; // a call at the audit level checks that the thread is as the build states
            }
            const catenae_test::flush_to_zero_scope scope(on);
            double                                  worst   = 0.0;
            std::size_t                             longest = 0;
            for (const excited how : {excited::by_a_square, excited::by_its_memory}) {
                const auto take = [&worst](double top) { worst = std::max(worst, top); };
                take(after_the_tail<crossover<sample, 1, 3, 4, redesign::steps>>(layout::third, how, longest));
                take(after_the_tail<crossover<sample, 1, 3, 4, redesign::ramps>>(layout::third, how, longest));
                take(after_the_tail<crossover<sample, 1, 2, 8, redesign::steps>>(layout::wide, how, longest));
                if constexpr (!emulated) {
                    take(after_the_tail<crossover<sample, 1, 4, 8, redesign::ramps>>(layout::third, how, longest));
                }
                // The longest are float's alone: a double's is seven times its frames.
                if constexpr (!emulated && std::is_same<sample, float>::value) {
                    take(after_the_tail<crossover<sample, 1, 8, 4, redesign::steps>>(layout::octave, how, longest));
                    take(after_the_tail<crossover<sample, 1, 4, 8, redesign::steps>>(layout::wide, how, longest));
                }
            }
            std::printf(
                "[ crossover design ] exact tail, %s, flush-to-zero %s: after it the largest value is %.3g of the "
                "residue, the longest tail run %lu frames\n",
                name_of<sample>(), on ? "on" : "off", worst, count(longest));
            EXPECT_LE(worst, 1.0);
        }
    }

    /// The largest value of any band from the practical tail on, over the response's peak: `frames` past
    /// it are read.
    template <typename S, std::size_t Bands, std::size_t Order>
    double after_the_practical_tail(layout which) {
        constexpr std::size_t                               buffer = 256;
        const auto                                          design = filter_of<S, Bands, Order>(which);
        rig<crossover<S, 1, Bands, Order, redesign::steps>> mine(design);
        std::vector<S>                                      in(buffer, S{0});
        std::vector<S>                                      out(buffer * Bands);
        const std::size_t                                   tail = design.practical_tail_frames();
        double                                              peak = 0.0;
        double                                              left = 0.0;
        in[0]                                                    = S{1};
        EXPECT_LE(tail, design.tail_frames());
        for (std::size_t at = 0; at < tail + 2 * buffer; at += buffer) {
            mine.run(in.data(), buffer, out.data());
            in[0] = S{0};
            for (std::size_t i = 0; i < buffer * Bands; ++i) {
                const double v = std::fabs(static_cast<double>(out[i]));
                peak           = std::max(peak, v);
                left           = at + i / Bands >= tail ? std::max(left, v) : left;
            }
        }
        return left / peak;
    }

    // @relation(CAT-CROSSOVER-DESIGN-021, scope=function)
    TYPED_TEST(crossover_design_formats, ThePracticalTailCoversTheDecay) {
        using sample     = TypeParam;
        double     worst = 0.0;
        const auto at    = [&worst](auto n) {
            constexpr std::size_t bands = decltype(n)::value;
            for (const layout which : every_layout) {
                const double four  = after_the_practical_tail<sample, bands, 4>(which);
                const double eight = after_the_practical_tail<sample, bands, 8>(which);
                EXPECT_LE(four, 1e-6) << bands << " bands, order 4, " << name_of(which);
                EXPECT_LE(eight, 1e-6) << bands << " bands, order 8, " << name_of(which);
                worst = std::max(worst, std::max(four, eight));
            }
        };
#if defined(CATENAE_TEST_EMULATED)
        over<2, 4>(at);
#else
        over<2, 3, 4, 5, 6, 8, 10>(at);
#endif
        std::printf(
            "[ crossover design ] practical tail, %s: from it on no band is above %.1f dB of the response's peak\n",
            name_of<sample>(), decibels(worst));
    }

    // --- One set of numbers for a range ----------------------------------------------------------

    /// What a host keeps of a design: the practical tail, the exact one, the residue and the deviation.
    using kept = std::array<double, 4>;

    constexpr std::array<const char*, 4> kept_names = {"practical tail", "exact tail", "residue", "deviation"};

    template <typename S, std::size_t Bands, std::size_t Order>
    kept kept_of(const std::vector<double>& hertz) {
        const auto design = filter_of<S, Bands, Order>(spec_of<S, Bands>(hertz));
        return {static_cast<double>(design.practical_tail_frames()), static_cast<double>(design.tail_frames()),
                residue_of(design.flush_residue()), static_cast<double>(design.latency().deviation)};
    }

    /// `n` designs of two bands, their corners from `low` to `high` evenly in the logarithm.
    template <typename S, std::size_t Order>
    std::vector<kept> over_a_range(double low, double high, std::size_t n) {
        std::vector<kept> out;
        for (std::size_t i = 0; i < n; ++i) {
            const double part = static_cast<double>(i) / static_cast<double>(n - 1);
            out.push_back(kept_of<S, 2, Order>({std::min(low * std::pow(high / low, part), 23520.0)}));
        }
        return out;
    }

    /// The most each number of any corner is over the larger of those of two others about it, over every
    /// two: for a corner that is the least before it or the least after it, the larger of the two.
    template <typename S, std::size_t Order>
    void the_ends_hold_a_range() {
        const std::vector<kept> all = over_a_range<S, Order>(20.0, 23520.0, sized<std::size_t>(4001, 101));
        for (std::size_t k = 0; k < kept_names.size(); ++k) {
            std::vector<double> after(all.size());
            double              least = std::numeric_limits<double>::infinity();
            for (std::size_t i = all.size(); i-- > 0;) {
                least    = std::min(least, all[i][k]);
                after[i] = least;
            }
            double most   = 0.0;
            double before = std::numeric_limits<double>::infinity();
            for (std::size_t i = 0; i < all.size(); ++i) {
                before = std::min(before, all[i][k]);
                most   = std::max(most, all[i][k] / std::max(before, after[i]));
            }
            std::printf("[ crossover design ] a range, %s, order %lu: the most a corner's %s is over the larger of the "
                        "ends' is %.9f, over every range of %lu corners\n",
                        name_of<S>(), count(Order), kept_names[k], most, count(all.size()));
            // A last bit of the format is what another maths library may move two neighbours by.
            EXPECT_LE(most, 1.0 + 1e-6) << kept_names[k] << ", order " << Order;
        }
    }

    /// The most of each number from 10 to 20 kHz over the lowest corner's, which `want` says to a part in
    /// a hundred.
    template <typename S, std::size_t Order>
    void the_lowest_corner_does_not(const kept& want) {
        const std::vector<kept> all = over_a_range<S, Order>(10000.0, 20000.0, 201);
        for (std::size_t k = 0; k < kept_names.size(); ++k) {
            double most = 0.0;
            for (const kept& one : all) {
                most = std::max(most, one[k] / all.front()[k]);
            }
            std::printf(
                "[ crossover design ] from 10 to 20 kHz, %s, order %lu: the largest %s is %.3f times the lowest "
                "corner's\n",
                name_of<S>(), count(Order), kept_names[k], most);
            EXPECT_NEAR(most, want[k], 0.01 * want[k]) << kept_names[k] << ", order " << Order;
        }
    }

    // @relation(CAT-CROSSOVER-DESIGN-022, scope=function)
    TYPED_TEST(crossover_design_formats, TheEndsOfARangeHoldItAtTwoBands) {
        using sample = TypeParam;
        the_ends_hold_a_range<sample, 4>();
        the_ends_hold_a_range<sample, 8>();
#if !defined(CATENAE_TEST_EMULATED) // the other orders it is true of, more than a board's code memory has room for
        the_ends_hold_a_range<sample, 1>();
        the_ends_hold_a_range<sample, 3>();
        the_ends_hold_a_range<sample, 5>();
        the_ends_hold_a_range<sample, 7>();
        the_ends_hold_a_range<sample, 9>();
        the_ends_hold_a_range<sample, 11>();
        the_ends_hold_a_range<sample, 12>();
        the_ends_hold_a_range<sample, 13>();
        the_ends_hold_a_range<sample, 15>();
        the_ends_hold_a_range<sample, 16>();
#endif
        // A double's residue is one value at every corner, and its exact tail runs to its own range's end.
        const bool narrow = sizeof(sample) == sizeof(float);
        the_lowest_corner_does_not<sample, 4>({2.07, narrow ? 2.22 : 2.25, narrow ? 4.78 : 1.0, 5.48});
        the_lowest_corner_does_not<sample, 8>({1.96, narrow ? 1.98 : 2.0, narrow ? 5.76 : 1.0, 3.41});
    }

    // --- The response ----------------------------------------------------------------------------

    /// `n` tones from `low` to `high` hertz, evenly in the logarithm, in cycles per sample.
    std::vector<double> tones(std::size_t n, double low, double high) {
        std::vector<double> out(n);
        for (std::size_t i = 0; i < n; ++i) {
            out[i] = low * std::pow(high / low, static_cast<double>(i) / static_cast<double>(n - 1)) / rate;
        }
        return out;
    }

    /// Every band's response at each of `at`, the transform of the static form's impulse response, in
    /// double over `frames` frames of it.
    template <std::size_t Bands, std::size_t Order>
    std::vector<std::array<std::complex<double>, Bands>> responses(const crossover_design<double, Bands, Order>& design,
                                                                   const std::vector<double>& at, std::size_t frames) {
        rig<crossover<double, 1, Bands, Order, redesign::steps>> mine(design);
        std::vector<std::array<std::complex<double>, Bands>>     out(at.size());
        std::vector<std::complex<double>>                        turn(at.size(), {1.0, 0.0});
        std::vector<std::complex<double>>                        step;
        for (const double nu : at) {
            step.push_back(std::polar(1.0, -2.0 * pi * nu));
        }
        std::array<double, Bands> h{};
        for (std::size_t n = 0; n < frames; ++n) {
            const double x = n == 0 ? 1.0 : 0.0;
            mine.run(&x, 1, h.data());
            for (std::size_t t = 0; t < at.size(); ++t) {
                const double re = turn[t].real();
                const double im = turn[t].imag();
                for (std::size_t b = 0; b < Bands; ++b) {
                    out[t][b] += std::complex<double>(h[b] * re, h[b] * im);
                }
                // Written out: a complex product asks after a not-a-number, which costs more than it.
                turn[t] = {re * step[t].real() - im * step[t].imag(), re * step[t].imag() + im * step[t].real()};
            }
        }
        return out;
    }

    /// The worst level of a crossover's sum from its input's, in dB, over 36 tones from 20 Hz to 20 kHz
    /// and the four layouts, at every count of `Counts`: in float by tones run through it, each settled
    /// 20,000 frames and fitted over 12,000, and in double from the impulse response.
    template <typename S, std::size_t Order, std::size_t... Counts>
    double worst_level() {
        const std::vector<double> at    = tones(sized<std::size_t>(36, 3), 20.0, 20000.0);
        double                    worst = 0.0;
        over<Counts...>([&worst, &at](auto n) {
            constexpr std::size_t bands = decltype(n)::value;
            for (const layout which : every_layout) {
                const auto design = filter_of<S, bands, Order>(which);
                if constexpr (sizeof(S) == sizeof(float)) {
                    for (const double nu : at) {
                        const auto gains = tone_gains(design, nu, 20000, 12000);
                        worst            = std::max(worst, std::fabs(decibels(std::abs(gains[bands]))));
                    }
                }
                else if (!emulated || which == layout::third) {
                    // Twice the practical tail is 240 dB of decay and more.
                    for (const auto& gains : responses(design, at, 2 * design.practical_tail_frames())) {
                        std::complex<double> sum = 0.0;
                        for (const std::complex<double>& band : gains) {
                            sum += band;
                        }
                        worst = std::max(worst, std::fabs(decibels(std::abs(sum))));
                    }
                }
            }
        });
        return worst;
    }

    // @relation(CAT-CROSSOVER-006, scope=function)
    TYPED_TEST(crossover_design_formats, TheBandsSumToAnAllPass) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        const double four  = worst_level<sample, 4, 2, 5>();
        const double eight = worst_level<sample, 8, 3>();
#else
        const double four  = worst_level<sample, 4, 2, 3, 4, 5, 6, 7, 8, 9, 10>();
        const double eight = worst_level<sample, 8, 2, 3, 4, 5, 6, 7, 8, 9, 10>();
#endif
        std::printf(
            "[ crossover design ] the sum, %s, %s: at most %.3g dB from the input's level at order 4 and %.3g at "
            "order 8\n",
            name_of<sample>(), emulated ? "a few counts of bands and 3 tones" : "2 to 10 bands and 36 tones", four,
            eight);
        const double most = sizeof(sample) == sizeof(float) ? 0.005 : 1e-11;
        EXPECT_LT(four, most);
        EXPECT_LT(eight, most);
    }

    /// The largest distance of a band's gain, as a complex number, from the closed form at the design's
    /// `g`, and of the sum's, over five tones.
    template <typename S, std::size_t Order, std::size_t Bands>
    double from_the_closed_form(layout which) {
        const auto        design = filter_of<S, Bands, Order>(which);
        const closed_form exact(design);
        double            far = 0.0;
        for (const double hertz : {50.0, 300.0, 1000.0, 5000.0, 15000.0}) {
            const double nu    = hertz / rate;
            const auto   gains = tone_gains(design, nu, 30000, sized<std::size_t>(12000, 6000));
            const auto   want  = exact.bands(static_cast<long double>(nu));
            std::size_t  band  = 0;
            for (const complex_long& one : want) {
                far = std::max(far, std::abs(gains[band] - std::complex<double>(one)));
                ++band;
            }
            const complex_long sum = exact.sum(static_cast<long double>(nu));
            EXPECT_NEAR(static_cast<double>(std::abs(sum)), 1.0, 1e-14);
            far = std::max(far, std::abs(gains[Bands] - std::complex<double>(sum)));
        }
        return far;
    }

    // @relation(CAT-CROSSOVER-007, scope=function)
    TYPED_TEST(crossover_design_formats, EachBandIsItsClosedForm) {
        using sample = TypeParam;
        double four  = from_the_closed_form<sample, 4, 2>(layout::wide);
        double eight = from_the_closed_form<sample, 8, 3>(layout::wide);
        if constexpr (!emulated) {
            four  = std::max(four, from_the_closed_form<sample, 4, 3>(layout::wide));
            four  = std::max(four, from_the_closed_form<sample, 4, 5>(layout::wide));
            four  = std::max(four, from_the_closed_form<sample, 4, 8>(layout::octave));
            eight = std::max(eight, from_the_closed_form<sample, 8, 2>(layout::wide));
            eight = std::max(eight, from_the_closed_form<sample, 8, 5>(layout::wide));
            eight = std::max(eight, from_the_closed_form<sample, 8, 8>(layout::octave));
        }
        std::printf(
            "[ crossover design ] the bands, %s: each and their sum within %.3g of the closed form at order 4 and "
            "%.3g at order 8\n",
            name_of<sample>(), four, eight);
        const double most = sizeof(sample) == sizeof(float) ? 1e-4 : 1e-12;
        EXPECT_LT(four, most);
        EXPECT_LT(eight, most);
    }

    /// The largest angle between two neighbouring bands at the frequency they cross at, in degrees; and in
    /// the layout whose crossovers are far from one another, each of the two 6.02 dB down there.
    template <typename S, std::size_t Bands, std::size_t Order>
    double angle_at_the_crossings(layout which) {
        const auto spec   = spec_of<S, Bands>(which);
        const auto design = filter_of<S, Bands, Order>(spec);
        double     far    = 0.0;
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            const auto gains =
                tone_gains(design, static_cast<double>(spec.frequency[s]), 30000, sized<std::size_t>(12000, 6000));
            far = std::max(far, std::fabs(std::arg(gains[s + 1] / gains[s])) * 180.0 / pi);
            if (which == layout::wide) {
                EXPECT_NEAR(decibels(std::abs(gains[s])), -6.02, 0.02) << Order << ", crossover " << s;
                EXPECT_NEAR(decibels(std::abs(gains[s + 1])), -6.02, 0.02) << Order << ", crossover " << s;
            }
        }
        return far;
    }

    // @relation(CAT-CROSSOVER-008, scope=function)
    TYPED_TEST(crossover_design_formats, NeighboursAreInPhaseWhereTheyCross) {
        using sample      = TypeParam;
        const double most = sizeof(sample) == sizeof(float) ? 0.003 : 1e-10;
        for (const layout which : {layout::wide, layout::octave, layout::third}) {
            if (emulated && which != layout::third) {
                continue;
            }
            const double four  = angle_at_the_crossings<sample, 4, 4>(which);
            const double eight = angle_at_the_crossings<sample, 4, 8>(which);
            std::printf(
                "[ crossover design ] neighbours where they cross, %s, 4 bands, %s: within %.3g degrees at order "
                "4 and %.3g at order 8\n",
                name_of<sample>(), name_of(which), four, eight);
            EXPECT_LT(four, most) << "order 4, " << name_of(which);
            EXPECT_LT(eight, most) << "order 8, " << name_of(which);
        }
    }

    /// The range of a sum's level, in dB, over bands at gains.
    struct level_range {
        double low;  ///< the lowest
        double high; ///< the highest
    };

    /// The level of the sum of bands an octave apart with a gain on each, over 240 tones from 20 Hz to
    /// 23.9 kHz: every choice of `a` and `b` but the two that are all alike.
    template <std::size_t Bands, std::size_t Order>
    level_range summed_at_gains(const std::vector<std::array<std::complex<double>, Bands>>& bands, double a, double b) {
        level_range got{1e9, -1e9};
        for (std::size_t choice = 1; choice + 1 < (std::size_t{1} << Bands); ++choice) {
            for (const auto& at_tone : bands) {
                std::complex<double> sum = 0.0;
                for (std::size_t i = 0; i < Bands; ++i) {
                    sum += at_tone[i] * (((choice >> i) & 1U) != 0 ? b : a);
                }
                const double level = decibels(std::max(std::abs(sum), 1e-300));
                got                = {std::min(got.low, level), std::max(got.high, level)};
            }
        }
        return got;
    }

    template <std::size_t Bands, std::size_t Order>
    void gains_hold_the_sum(double lowest) {
        std::vector<double> hertz(Bands - 1);
        for (std::size_t s = 0; s < hertz.size(); ++s) {
            hertz[s] = lowest * std::exp2(static_cast<double>(s));
        }
        const auto design = filter_of<double, Bands, Order>(spec_of<double, Bands>(hertz));
        const auto bands =
            responses(design, tones(sized<std::size_t>(240, 24), 20.0, 23900.0), 2 * design.practical_tail_frames());
        const double      up     = std::pow(10.0, 12.0 / 20.0);
        const level_range raised = summed_at_gains<Bands, Order>(bands, 1.0, up);
        const level_range muted  = summed_at_gains<Bands, Order>(bands, 0.0, 1.0);
        std::printf("[ crossover design ] each band at 0 or 12 dB, %lu bands, order %lu: the sum from %+.10f to %+.10f "
                    "dB; some muted, to %+.10f\n",
                    count(Bands), count(Order), raised.low, raised.high, muted.high);
        EXPECT_GE(raised.low, -1e-9);
        EXPECT_LE(raised.high, 12.0 + 1e-9);
        EXPECT_LE(muted.high, 1e-9);
        // The bands are raised and muted for the most of the range, so the bounds are reached, not idle.
        EXPECT_LT(raised.low, 0.1);
        EXPECT_GT(raised.high, 11.9);
        EXPECT_LT(muted.low, -40.0);
    }

    // @relation(CAT-CROSSOVER-009, scope=function)
    TEST(crossover_gains, TheSumStaysWithinTheRangeOfTheBandsGains) {
        gains_hold_the_sum<2, 4>(500.0);
        gains_hold_the_sum<3, 4>(500.0);
        gains_hold_the_sum<4, 4>(250.0);
        gains_hold_the_sum<2, 8>(500.0);
        gains_hold_the_sum<3, 8>(500.0);
        gains_hold_the_sum<4, 8>(250.0);
        // At the crossing one side 12 dB up is 7.93 dB, and its phase the all-pass's.
        const auto design = filter_of<double, 2, 4>(crossover_spec<double, 2>{{1000.0 / rate}});
        const auto bands  = responses(design, {1000.0 / rate}, 2 * design.practical_tail_frames())[0];
        const auto up     = std::pow(10.0, 12.0 / 20.0) * bands[1] + bands[0];
        EXPECT_NEAR(decibels(std::abs(up)), 7.93, 0.005);
        EXPECT_NEAR(std::arg(up / (bands[0] + bands[1])), 0.0, 1e-12);
    }

} // namespace
