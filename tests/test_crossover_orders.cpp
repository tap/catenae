/// @file test_crossover_orders.cpp
/// @brief The crossover at the orders other than 4 and 8, in `float` and `double`: each side and its
/// polarity, the words, the tables, how many bands each order holds, the tree worked by hand and the
/// closed form. test_crossover_orders_forms.cpp has the two forms, the tails and the pins.
//
// Copyright 2026 Timothy Place
//
// Orders 4 and 8 are test_crossover.cpp's, test_crossover_design.cpp's and test_crossover_ramp.cpp's,
// over many counts of bands; here an order is one shape of four bands, whose three crossovers have an
// all-pass on either side of the first split (crossover_orders_shapes.h).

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
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/crossover.h"
#include "catenae/crossover_design.h"
#include "catenae/svf_design.h"
#include "catenae_test/floating_point.h"
#include "crossover_measures.h"
#include "crossover_orders_shapes.h"
#include "crossover_support.h"

namespace {

    using crossover_orders_shapes::count;
    using crossover_orders_shapes::every_order;
    using crossover_orders_shapes::shapes;
    using crossover_support::bits_of;
    using crossover_support::channels_are_their_own;
    using crossover_support::closed_form;
    using crossover_support::corners_of_the_range;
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
    using crossover_support::is_the_tree_by_hand;
    using crossover_support::layout;
    using crossover_support::level_range;
    using crossover_support::name_of;
    using crossover_support::noise_of;
    using crossover_support::over;
    using crossover_support::pi;
    using crossover_support::rate;
    using crossover_support::redesign;
    using crossover_support::responses;
    using crossover_support::rig;
    using crossover_support::sized;
    using crossover_support::spec_of;
    using crossover_support::sum_of;
    using crossover_support::summed_at_gains;
    using crossover_support::tone_gains;
    using crossover_support::tones;
    using crossover_support::tree_by_hand;
    using crossover_support::usable;

    template <typename Shape>
    class crossover_orders : public ::testing::Test {};

    TYPED_TEST_SUITE(crossover_orders, shapes, );

    // --- The words and the counts ----------------------------------------------------------------

    /// The Butterworth a side runs, once at an odd order and twice at an even one.
    constexpr std::size_t butterworth_of(std::size_t order) {
        return order % 2 != 0 ? order : order / 2;
    }

    // Each word against its definition, over corners at both ends of the range and in it.
    // @relation(CAT-CROSSOVER-DESIGN-004, scope=function)
    TYPED_TEST(crossover_orders, TheWordsAreTheOrders) {
        using sample                = typename TypeParam::sample;
        constexpr std::size_t order = TypeParam::order;
        constexpr std::size_t n     = butterworth_of(order);
        constexpr std::size_t pairs = n / 2;
        constexpr bool        pole  = n % 2 != 0;
        constexpr bool        half  = pole && order % 2 == 0; // the two poles that are one, as a pair of Q 1/2
        constexpr std::size_t words =
            1 + (pole ? std::size_t{1} : std::size_t{0}) + 2 * pairs + (half ? std::size_t{2} : std::size_t{0});
        constexpr double                      close = 8.0 * static_cast<double>(std::numeric_limits<sample>::epsilon());
        constexpr std::array<std::size_t, 16> listed = {2, 4, 4, 3, 6, 6, 8, 5, 10, 8, 12, 7, 14, 10, 16, 9};
        using words_type                             = typename TypeParam::filter::words_type;
        static_assert(std::tuple_size<typename words_type::value_type>::value == words, "the words of a crossover");
        static_assert(listed[order - 1] == words, "as the card lists them");
        const std::array<crossover_spec<sample, 4>, 3> asked = {
            spec_of<sample, 4>(layout::wide), spec_of<sample, 4>(layout::third),
            crossover_spec<sample, 4>{
                {catenae::svf_min_frequency<sample>, sample(0.3), catenae::crossover_max_frequency<sample>}}};
        for (const auto& spec : asked) {
            const auto filter = filter_of<sample, 4, order>(spec);
            for (std::size_t s = 0; s < 3; ++s) {
                const auto&  w = filter.words()[s];
                const sample g = w[0];
                const double f = static_cast<double>(spec.frequency[s]);
                const double t = f <= 0.25 ? std::tan(pi * f) : 1.0 / std::tan(pi * (0.5 - f));
                EXPECT_NEAR(static_cast<double>(g), t, close * t);
                EXPECT_EQ(bits_of(filter.g()[s]), bits_of(g));
                std::size_t at = 1;
                if constexpr (pole) {
                    EXPECT_EQ(bits_of(w[at]), bits_of(g / (sample(1) + g))) << "crossover " << s;
                    ++at;
                }
                const auto pair = [&](sample k) {
                    const sample a1 = sample(1) / (sample(1) + g * (g + k));
                    EXPECT_EQ(bits_of(w[at]), bits_of(a1)) << "crossover " << s << ", word " << at;
                    EXPECT_EQ(bits_of(w[at + 1]), bits_of(g * a1)) << "crossover " << s << ", word " << at + 1;
                    at += 2;
                };
                double above = 3.0;
                for (std::size_t i = 0; i < pairs; ++i) {
                    const sample k = catenae::detail::butterworth_k<sample>(n, i);
                    EXPECT_LT(static_cast<double>(k), above) << "the sharpest last";
                    above = static_cast<double>(k);
                    pair(k);
                }
                if constexpr (half) {
                    pair(sample(2));
                }
                EXPECT_EQ(at, words);
            }
        }
    }

    // The k themselves: each pair's 2 cos of its poles' angle from the axis.
    // @relation(CAT-CROSSOVER-DESIGN-004, scope=function)
    TEST(crossover_orders_all, TheDampingsAreTheButterworths) {
        for (std::size_t n = 2; n <= 16; ++n) {
            std::vector<double> want; // of the poles left of the axis, exp(j pi (2 m + n - 1) / (2 n)), m from 1
            for (std::size_t m = 1; m <= n / 2; ++m) {
                want.push_back(-2.0 * std::cos(pi * static_cast<double>(2 * m + n - 1) / static_cast<double>(2 * n)));
            }
            std::sort(want.begin(), want.end(), [](double a, double b) { return a > b; });
            for (std::size_t i = 0; i < want.size(); ++i) {
                EXPECT_NEAR(static_cast<double>(catenae::detail::butterworth_k<float>(n, i)), want[i], 3e-7) << n;
                EXPECT_NEAR(catenae::detail::butterworth_k<double>(n, i), want[i], 1e-15) << n;
            }
        }
    }

    /// Whether `Bands` bands of this order fit where a size is 64 bits, and one more do not; elsewhere,
    /// whether as many fit.
    template <typename S, std::size_t Order, redesign Form, std::size_t Bands>
    constexpr bool holds_at_most() {
        if constexpr (Bands < 16 && sizeof(std::size_t) == 8) {
            return fits<S, Bands, Order, Form>() && !fits<S, Bands + 1, Order, Form>();
        }
        else {
            return fits<S, Bands, Order, Form>();
        }
    }

    template <typename S, redesign Form, std::size_t... Bands, std::size_t... I>
    constexpr bool every_order_holds(std::index_sequence<Bands...> /*bands*/, std::index_sequence<I...> /*orders*/) {
        return (holds_at_most<S, I + 1, Form, Bands>() && ...);
    }

    /// Whether the orders 1 to 16 hold these counts of bands.
    template <typename S, redesign Form, std::size_t... Bands>
    constexpr bool orders_hold() {
        static_assert(sizeof...(Bands) == 16, "an order each");
        return every_order_holds<S, Form>(std::index_sequence<Bands...>{}, std::make_index_sequence<16>{});
    }

    // @relation(CAT-CROSSOVER-060, scope=function)
    TEST(crossover_orders_all, TheMostBandsOfEachOrder) {
        constexpr redesign steps = redesign::steps;
        constexpr redesign ramps = redesign::ramps;
        static_assert(orders_hold<float, steps, 16, 16, 16, 16, 16, 16, 16, 16, 13, 16, 11, 16, 9, 13, 8, 14>(),
                      "in float, still");
        static_assert(orders_hold<float, ramps, 16, 16, 16, 16, 16, 16, 15, 16, 12, 15, 10, 16, 9, 12, 8, 14>(),
                      "in float, ramping");
        static_assert(orders_hold<double, steps, 16, 16, 16, 16, 11, 11, 8, 13, 7, 8, 6, 9, 5, 7, 4, 7>(),
                      "in double, still");
        static_assert(orders_hold<double, ramps, 16, 15, 15, 16, 10, 10, 8, 12, 6, 8, 5, 9, 5, 6, 4, 7>(),
                      "in double, ramping");
        SUCCEED() << "as constants";
    }

    /// The sections of the tree at each count of bands, `want` of them, and that a state has a value for each
    /// of their memories.
    template <std::size_t Order, std::size_t... Bands>
    void holds_a_value_each(const std::array<std::size_t, sizeof...(Bands)>& want) {
        std::size_t at   = 0;
        const auto  held = [&want, &at](std::size_t bands, std::size_t bytes) {
            std::vector<float> g(bands - 1);
            for (std::size_t s = 0; s < g.size(); ++s) {
                g[s] = 0.01F * static_cast<float>(s + 1);
            }
            tree_by_hand<float> hand(g, Order);
            EXPECT_EQ(hand.frame(0.0F).size(), bands);
            EXPECT_EQ(hand.sections(), want[at]) << bands << " bands, order " << Order;
            EXPECT_EQ(bytes, hand.memory().size() * sizeof(float)) << bands << " bands, order " << Order;
            ++at;
        };
        (held(Bands, sizeof(typename crossover<float, 1, Bands, Order, redesign::steps>::state)), ...);
    }

    // @relation(CAT-CROSSOVER-003, scope=function)
    TEST(crossover_orders_all, WhatAStateHolds) {
        holds_a_value_each<1, 2, 3, 4, 5, 6, 7, 8, 9, 10>({1, 2, 3, 4, 5, 6, 7, 8, 9});
        holds_a_value_each<2, 2, 3, 4, 5, 6, 7, 8, 9, 10>({1, 3, 5, 8, 11, 14, 17, 21, 25});
        holds_a_value_each<3, 2, 3, 4, 5, 6, 7, 8, 9, 10>({3, 7, 11, 16, 21, 26, 31, 37, 43});
        holds_a_value_each<5, 2, 3, 4, 5, 6, 7, 8, 9, 10>({5, 11, 17, 24, 31, 38, 45, 53, 61});
        holds_a_value_each<6, 2, 3, 4, 5, 6, 7, 8, 9, 10>({5, 12, 19, 28, 37, 46, 55, 66, 77});
        holds_a_value_each<7, 2, 3, 4, 5, 6, 7, 8, 9, 10>({7, 16, 25, 36, 47, 58, 69, 82, 95});
    }

    // @relation(CAT-CROSSOVER-DESIGN-002, CAT-CROSSOVER-DESIGN-006, scope=function)
    TYPED_TEST(crossover_orders, EveryCornerOfTheRangeIsTaken) {
        using sample                      = typename TypeParam::sample;
        constexpr std::size_t     order   = TypeParam::order;
        const std::vector<sample> corners = corners_of_the_range<sample>();
        for (const sample corner : corners) {
            const auto made = crossover_design<sample, 2, order>::from_spec({{corner}});
            ASSERT_TRUE(made.has_value()) << corner;
            EXPECT_TRUE(usable(made->numbers(), order)) << corner;
        }
        std::size_t shapes_made = 0;
        const auto  at          = [&shapes_made](auto n) {
            constexpr std::size_t bands = decltype(n)::value;
            if constexpr (fits<sample, bands, order, redesign::steps>()) {
                const auto made = crossover_design<sample, bands, order>::from_spec({});
                ASSERT_TRUE(made.has_value()) << bands;
                EXPECT_TRUE(usable(made->numbers(), order)) << bands;
                ++shapes_made;
            }
        };
#if defined(CATENAE_TEST_EMULATED)
        over<3, 4>(at);
#else
        over<2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16>(at);
#endif
        EXPECT_GE(shapes_made, sized<std::size_t>(3, 2));
    }

    // @relation(CAT-CROSSOVER-DESIGN-010, scope=function)
    TYPED_TEST(crossover_orders, ATableIsTheDesign) {
        using filter = typename TypeParam::filter;
        for (const layout which : every_layout) {
            const auto made  = filter_of<typename TypeParam::format, 4, TypeParam::order>(which);
            const auto table = filter::from_table(made.g(), made.numbers());
            EXPECT_EQ(differing(table.words(), made.words()), 0U) << name_of(which);
            EXPECT_EQ(bits_of(table.latency().nominal), bits_of(made.latency().nominal));
            EXPECT_EQ(table.tail_frames(), made.tail_frames());
            EXPECT_EQ(table.practical_tail_frames(), made.practical_tail_frames());
        }
    }

    // --- The tree --------------------------------------------------------------------------------

    // @relation(CAT-CROSSOVER-004, CAT-CROSSOVER-005, CAT-CROSSOVER-057, scope=function)
    TYPED_TEST(crossover_orders, IsTheTreeWorkedByHand) {
        is_the_tree_by_hand<typename TypeParam::sample, 4, TypeParam::order>();
    }

#if !defined(CATENAE_TEST_EMULATED) // trees of more bands than a board's code memory has room for
    // Above order 8 a side of five crossovers and more, from 11 bands, is a function of its own.
    // @relation(CAT-CROSSOVER-004, CAT-CROSSOVER-005, scope=function)
    TEST(crossover_orders_all, ManyBandsAreTheTreeWorkedByHand) {
        is_the_tree_by_hand<float, 16, 1>();
        is_the_tree_by_hand<float, 16, 2>();
        is_the_tree_by_hand<float, 16, 3>();
        is_the_tree_by_hand<float, 16, 6>();
        is_the_tree_by_hand<float, 13, 9>();
        is_the_tree_by_hand<float, 12, 10>();
        is_the_tree_by_hand<float, 16, 12>();
        is_the_tree_by_hand<float, 14, 16>();
        is_the_tree_by_hand<double, 11, 5>();
        is_the_tree_by_hand<double, 9, 12>();
    }
#endif

    // Each kind of section over three channels: a first-order one alone, Q 1/2, both kinds, and the longest
    // side.
    // @relation(CAT-CROSSOVER-010, scope=function)
    TEST(crossover_orders_all, EachChannelIsAStageOfItsOwn) {
        const auto held = [](auto o) {
            constexpr std::size_t order = decltype(o)::value;
            channels_are_their_own<float, 4, order, redesign::steps>();
            channels_are_their_own<float, 4, order, redesign::ramps>();
            if constexpr (!emulated) {
                channels_are_their_own<double, 4, order, redesign::ramps>();
            }
        };
#if defined(CATENAE_TEST_EMULATED)
        every_order<1, 2, 3>(held);
#else
        every_order<1, 2, 3, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15, 16>(held);
#endif
    }

    /// The side's response at x times its corner, from the literature: Butterworth's low-pass of the poles
    /// on the unit circle, once at an odd order and squared at an even one, and the high-pass its mirror,
    /// inverted where half an even order is odd.
    struct two_sides {
        std::complex<double> low;
        std::complex<double> high;
    };

    two_sides sides_of(std::size_t order, double x) {
        const std::size_t          n = butterworth_of(order);
        const std::complex<double> s(0.0, x);
        std::complex<double>       low(1.0, 0.0);
        std::complex<double>       high(1.0, 0.0);
        for (std::size_t m = 1; m <= n; ++m) {
            const std::complex<double> pole =
                std::polar(1.0, pi * static_cast<double>(2 * m + n - 1) / static_cast<double>(2 * n));
            low *= 1.0 / (s - pole);
            high *= s / (s - pole);
        }
        const double sign = order % 4 == 2 ? -1.0 : 1.0;
        return order % 2 != 0 ? two_sides{low, high} : two_sides{low * low, sign * high * high};
    }

    // Two bands are the two sides, whose sum has the input's level: the high one inverted at 2 and 6, 10
    // and 14, where without it the two would cancel as they cross.
    // @relation(CAT-CROSSOVER-057, scope=function)
    TEST(crossover_orders_all, TheSidesAreButterworthsOnceOrTwice) {
        const auto held = [](auto o) {
            constexpr std::size_t     order  = decltype(o)::value;
            const auto                design = filter_of<double, 2, order>(spec_of<double, 2>({1000.0}));
            const double              g      = design.g()[0];
            const std::vector<double> at     = tones(sized<std::size_t>(24, 6), 100.0, 15000.0);
            const auto                got    = responses(design, at, 2 * design.practical_tail_frames());
            for (std::size_t t = 0; t < at.size(); ++t) {
                const two_sides want = sides_of(order, std::tan(pi * at[t]) / g);
                EXPECT_LT(std::abs(got[t][0] - want.low), 1e-10) << "low, order " << order << ", " << at[t] * rate;
                EXPECT_LT(std::abs(got[t][1] - want.high), 1e-10) << "high, order " << order << ", " << at[t] * rate;
                EXPECT_NEAR(std::abs(want.low + want.high), 1.0, 1e-12) << "an all-pass, order " << order;
            }
            // At the crossover itself the two have the sign the sum needs: against each other they are 0.
            const two_sides cross = sides_of(order, 1.0);
            EXPECT_NEAR(std::abs(cross.low - cross.high), order % 2 == 0 ? 0.0 : 1.0, 1e-12) << order;
        };
#if defined(CATENAE_TEST_EMULATED)
        every_order<1, 2, 3, 6>(held);
#else
        every_order<1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16>(held);
#endif
    }

    // --- The response ----------------------------------------------------------------------------

    // Every band and the sum at 12 tones against the closed form of the design's `g`, over corners far
    // apart and a third of an octave apart.
    // @relation(CAT-CROSSOVER-006, CAT-CROSSOVER-007, scope=function)
    TYPED_TEST(crossover_orders, EachBandIsItsClosedForm) {
        using sample                = typename TypeParam::sample;
        constexpr std::size_t order = TypeParam::order;
        double                far   = 0.0;
        double                level = 0.0;
        for (const layout which : {layout::third, layout::wide}) {
            if (emulated && which == layout::wide) {
                continue;
            }
            const auto        design = filter_of<sample, 4, order>(which);
            const closed_form exact(design);
            for (const double nu : tones(sized<std::size_t>(12, 3), 25.0, 18000.0)) {
                const auto  gains = tone_gains(design, nu, 2 * design.practical_tail_frames(), 12000);
                const auto  want  = exact.bands(static_cast<long double>(nu));
                std::size_t band  = 0;
                for (const auto& one : want) {
                    far = std::max(far, std::abs(gains[band] - std::complex<double>(one)));
                    ++band;
                }
                const auto sum = exact.sum(static_cast<long double>(nu));
                EXPECT_NEAR(static_cast<double>(std::abs(sum)), 1.0, 1e-14);
                far   = std::max(far, std::abs(gains[4] - std::complex<double>(sum)));
                level = std::max(level, std::fabs(decibels(std::abs(gains[4]))));
            }
        }
        std::printf("[ crossover orders ] the bands, %s, order %lu: within %.3g of the closed form, the sum's level "
                    "within %.3g dB\n",
                    name_of<sample>(), count(order), far, level);
        const bool narrow = sizeof(sample) == sizeof(float);
        EXPECT_LT(far, narrow ? 2e-4 : 1e-12);
        EXPECT_LT(level, narrow ? 0.002 : 1e-11);
    }

    /// Each crossing of `Bands` bands: the angle its two neighbours stand at, in degrees, from `aside`, the
    /// largest; and, where the crossovers are far `apart`, that each is `down` dB under the input there, to what
    /// the next crossover, 17 times away, still takes of it at order 2.
    template <typename S, std::size_t Bands, std::size_t Order>
    double angle_from(double aside, const std::vector<double>& hertz, bool apart, double down) {
        const auto spec   = spec_of<S, Bands>(hertz);
        const auto design = filter_of<S, Bands, Order>(spec);
        double     far    = 0.0;
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            const auto   gains = tone_gains(design, static_cast<double>(spec.frequency[s]),
                                            2 * design.practical_tail_frames(), sized<std::size_t>(12000, 6000));
            const double angle = std::fabs(std::arg(gains[s + 1] / gains[s])) * 180.0 / pi;
            far                = std::max(far, std::fabs(angle - aside));
            if (apart) {
                EXPECT_NEAR(decibels(std::abs(gains[s])), down, Order == 2 ? 0.032 : 0.02)
                    << Order << ", crossover " << s;
                EXPECT_NEAR(decibels(std::abs(gains[s + 1])), down, Order == 2 ? 0.032 : 0.02)
                    << Order << ", crossover " << s;
            }
        }
        return far;
    }

    template <typename S, std::size_t Bands, std::size_t Order>
    double angle_from(double aside, layout which, double down) {
        return angle_from<S, Bands, Order>(aside, hertz_of(which, Bands), which == layout::wide, down);
    }

    // @relation(CAT-CROSSOVER-008, scope=function)
    TEST(crossover_orders_all, NeighboursOfAnEvenOrderAreInPhase) {
        double     narrow = 0.0;
        double     wide   = 0.0;
        const auto held   = [&](auto o) {
            constexpr std::size_t order = decltype(o)::value;
            narrow                      = std::max(narrow, angle_from<float, 4, order>(0.0, layout::third, -6.02));
            if constexpr (!emulated) {
                for (const layout which : {layout::wide, layout::octave}) {
                    narrow = std::max(narrow, angle_from<float, 4, order>(0.0, which, -6.02));
                    wide   = std::max(wide, angle_from<double, 4, order>(0.0, which, -6.02));
                }
                wide = std::max(wide, angle_from<double, 4, order>(0.0, layout::third, -6.02));
            }
        };
#if defined(CATENAE_TEST_EMULATED)
        every_order<2, 6>(held);
#else
        every_order<2, 6, 10, 12, 14, 16>(held);
#endif
        std::printf("[ crossover orders ] neighbours of an even order where they cross: within %.3g degrees in float "
                    "and %.3g in double\n",
                    narrow, wide);
        EXPECT_LT(narrow, 0.008);
        EXPECT_LT(wide, 1e-10);
    }

    // @relation(CAT-CROSSOVER-058, scope=function)
    TEST(crossover_orders_all, TwoBandsOfAnOddOrderStandAQuarterTurnApart) {
        double     narrow = 0.0;
        double     low    = 0.0;
        double     wide   = 0.0;
        const auto held   = [&](auto o) {
            constexpr std::size_t order = decltype(o)::value;
            narrow                      = std::max(narrow, angle_from<float, 2, order>(90.0, layout::wide, -3.0103));
            if constexpr (!emulated) {
                low  = std::max(low, angle_from<float, 2, order>(90.0, {20.0}, true, -3.0103));
                wide = std::max(wide, angle_from<double, 2, order>(90.0, layout::wide, -3.0103));
                wide = std::max(wide, angle_from<double, 2, order>(90.0, {20.0}, true, -3.0103));
            }
        };
#if defined(CATENAE_TEST_EMULATED)
        every_order<1, 3>(held);
#else
        every_order<1, 3, 5, 7, 9, 11, 13, 15>(held);
#endif
        std::printf("[ crossover orders ] two bands of an odd order where they cross: within %.3g degrees of a quarter "
                    "turn in float, %.3g at 20 Hz, and %.3g in double\n",
                    narrow, low, wide);
        EXPECT_LT(narrow, 0.001);
        EXPECT_LT(low, 0.015);
        EXPECT_LT(wide, 1e-10);
    }

    /// The range of the sum of `Bands` bands an octave apart, each at 0 or 12 dB, held between the two, and
    /// with some muted not above the input.
    template <std::size_t Bands, std::size_t Order>
    void gains_hold_the_sum() {
        const auto design = filter_of<double, Bands, Order>(
            spec_of<double, Bands>(Bands == 2 ? std::vector<double>{500.0} : std::vector<double>{500.0, 1000.0}));
        const auto bands =
            responses(design, tones(sized<std::size_t>(120, 24), 20.0, 23900.0), 2 * design.practical_tail_frames());
        const level_range raised = summed_at_gains<Bands, Order>(bands, 1.0, std::pow(10.0, 12.0 / 20.0));
        const level_range muted  = summed_at_gains<Bands, Order>(bands, 0.0, 1.0);
        EXPECT_GE(raised.low, -1e-9) << Bands << " bands, order " << Order;
        EXPECT_LE(raised.high, 12.0 + 1e-9) << Bands << " bands, order " << Order;
        EXPECT_LE(muted.high, 1e-9) << Bands << " bands, order " << Order;
        EXPECT_LT(raised.low, 0.1) << "the least gain is reached, order " << Order;
        EXPECT_GT(raised.high, 11.9) << "the largest, order " << Order;
    }

    // @relation(CAT-CROSSOVER-009, scope=function)
    TEST(crossover_orders_all, TheSumStaysWithinTheRangeOfTheBandsGains) {
        const auto held = [](auto o) {
            constexpr std::size_t order = decltype(o)::value;
            gains_hold_the_sum<order % 2 == 0 ? 3 : 2, order>();
        };
#if defined(CATENAE_TEST_EMULATED)
        every_order<1, 2, 3, 6>(held);
#else
        every_order<1, 2, 3, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15, 16>(held);
#endif
        // One side 12 dB up where two bands cross: the sum's level, and its angle from the all-pass's there,
        // and the most that is over the tones.
        const double up     = std::pow(10.0, 12.0 / 20.0);
        const auto   raised = [up](auto o, double level) {
            constexpr std::size_t order  = decltype(o)::value;
            const auto            design = filter_of<double, 2, order>(spec_of<double, 2>({1000.0}));
            std::vector<double>   at     = tones(sized<std::size_t>(240, 24), 100.0, 10000.0);
            at.push_back(1000.0 / rate);
            const auto bands = responses(design, at, 2 * design.practical_tail_frames());
            double     most  = 0.0;
            for (const auto& b : bands) {
                most = std::max(most, std::fabs(std::arg((b[0] + up * b[1]) / (b[0] + b[1]))) * 180.0 / pi);
            }
            EXPECT_NEAR(decibels(std::abs(bands.back()[0] + up * bands.back()[1])), level, 0.005) << order;
            std::printf("[ crossover orders ] one side 12 dB up, order %lu: %.3f dB at the crossover, the sum's phase "
                            "within %.3f degrees of the all-pass's\n",
                          count(order), decibels(std::abs(bands.back()[0] + up * bands.back()[1])), most);
            return most;
        };
        EXPECT_NEAR(raised(std::integral_constant<std::size_t, 3>{}, 9.255), 36.76, sized(0.02, 1.0));
        EXPECT_NEAR(raised(std::integral_constant<std::size_t, 2>{}, 7.926), 0.0, 1e-9);
    }

    /// The most the bands of order 1, summed in the format, are off the input, and how many frames' sums are
    /// not its bits: `in` through `from`'s corners for its first half and over `ramp` frames to `to`'s.
    template <typename S, std::size_t Bands>
    double off_the_input(const std::vector<S>& in, const std::vector<double>& from, const std::vector<double>& to,
                         std::uint32_t ramp, std::size_t& apart) {
        rig<crossover<S, 1, Bands, 1>> mine(filter_of<S, Bands, 1>(spec_of<S, Bands>(from)));
        const std::size_t              half = in.size() / 2;
        std::vector<S>                 out(in.size() * Bands);
        mine.run(in.data(), half, out.data());
        mine.set(filter_of<S, Bands, 1>(spec_of<S, Bands>(to)), ramp);
        mine.run(in.data() + half, half, out.data() + half * Bands);
        EXPECT_FALSE(mine.stage.latency().nominal > 0.0F);
        EXPECT_FALSE(mine.stage.latency().deviation > 0.0F);
        double far = 0.0;
        apart      = 0;
        for (std::size_t i = 0; i < in.size(); ++i) {
            const S sum = sum_of<Bands>(out.data() + i * Bands);
            far         = std::max(far, std::fabs(static_cast<double>(sum) - static_cast<double>(in[i])));
            apart += bits_of(sum) != bits_of(in[i]) ? std::size_t{1} : std::size_t{0};
        }
        return far;
    }

    /// `n` corners from `top` down, each `apart` times the next.
    std::vector<double> crowded_under(double top, double apart, std::size_t n) {
        std::vector<double> hertz(n);
        for (std::size_t s = 0; s < n; ++s) {
            hertz[s] = top / std::pow(apart, static_cast<double>(n - 1 - s));
        }
        return hertz;
    }

    // At rest and in a ramp, noise and a ramp in the middle of the range; and then the input of Nyquist's
    // frequency, which fills the memory most, as every corner leaves the top for 30 Hz: over 64 frames the sum
    // is as near, and over fewer the bands are many times the input and are rounded as numbers of that size.
    // @relation(CAT-CROSSOVER-059, scope=function)
    TEST(crossover_orders_all, AtOrderOneTheSumIsTheInput) {
        const auto held = [](auto sample_of, auto n, double most, double least_of_a_jump, double most_of_a_jump) {
            using sample                = decltype(sample_of);
            constexpr std::size_t bands = decltype(n)::value;
            std::size_t           apart = 0;
            const auto            in    = noise_of<sample>(sized<std::size_t>(49152, 4096), 97);
            const double          far   = off_the_input<sample, bands>(in, hertz_of(layout::wide, bands),
                                                                       hertz_of(layout::third, bands), 480, apart);
            std::printf("[ crossover orders ] order 1, %s, %lu bands: %lu of %lu frames' sums are not the input's "
                        "bits, off by at most %.3g\n",
                        name_of<sample>(), count(bands), count(apart), count(in.size()), far);
            EXPECT_GT(apart, 0U) << "in value and not in bits";
            EXPECT_LT(far, most);
            std::vector<sample> nyquist(4000);
            for (std::size_t i = 0; i < nyquist.size(); ++i) {
                nyquist[i] = i % 2 != 0 ? sample(0.4999) : sample(-0.4999);
            }
            const auto from = crowded_under(23520.0, 1.0001, bands - 1);
            const auto to   = crowded_under(30.0, 1.001, bands - 1);
            for (const std::uint32_t ramp :
                 {std::uint32_t{0}, std::uint32_t{2}, std::uint32_t{64}, std::uint32_t{480}}) {
                const double off = off_the_input<sample, bands>(nyquist, from, to, ramp, apart);
                std::printf("[ crossover orders ] order 1, %s, %lu bands, from the top over %lu frames: off by at most "
                            "%.3g\n",
                            name_of<sample>(), count(bands), count(ramp), off);
                EXPECT_LT(off, ramp < 64 ? most_of_a_jump : most) << "over " << ramp;
                if (ramp < 64) {
                    EXPECT_GT(off, least_of_a_jump) << "over " << ramp;
                }
            }
        };
        held(0.0F, std::integral_constant<std::size_t, 4>{}, 1.2e-7, 1.0e-6, 4.0e-6);
        if constexpr (!emulated) {
            held(0.0, std::integral_constant<std::size_t, 4>{}, 2.3e-16, 1.0e-15, 6.0e-15);
            held(0.0F, std::integral_constant<std::size_t, 16>{}, 2.4e-7, 3.0e-6, 1.0e-5);
            held(0.0, std::integral_constant<std::size_t, 16>{}, 4.5e-16, 5.0e-15, 2.5e-14);
        }
    }

} // namespace
