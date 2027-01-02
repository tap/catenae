/// @file test_cuts_svf_design.cpp
/// @brief The state-variable filter's cuts as designs (include/catenae/svf_design.h, svf_controlled_design.h): one
/// to four sections, an order in the spec beside its own type and beside the formula, its rows given back, what it
/// refuses, and a range of corners.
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
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad_design.h"
#include "catenae/latency_band.h"
#include "catenae/mailbox.h"
#include "catenae/response.h"
#include "catenae/svf.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"
#include "catenae/svf_rows.h"
#include "catenae/table_view.h"
#include "cuts_support.h"
#include "rows_support.h"
#include "svf_cuts_support.h"

namespace {

    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::status;
    using catenae::svf_controlled_design;
    using catenae::svf_design;
    using catenae::svf_response;
    using catenae::svf_spec;
    using cuts_support::each_order;
    using svf_cuts_support::corners_of;
    using svf_cuts_support::cut;
    using svf_cuts_support::k_responses;
    using svf_cuts_support::real_of;

    /// The corners a test takes of a format's range: fewer on an emulated core.
#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t k_corners = 3;
#else
    constexpr std::size_t k_corners = 21;
#endif

    template <typename S>
    constexpr bool k_fixed = catenae::format_traits<S>::is_fixed_point;

    /// How near a cut's words are to its formula's magnitude: what the requirements state.
    template <typename S>
    constexpr double k_from_the_formula = k_fixed<S> ? 2e-4 : (std::is_same<S, double>::value ? 5e-11 : 1.2e-3);

    template <typename S>
    class svf_cuts : public ::testing::Test {};

    using formats = ::testing::Types<float, double, q15, q31, q4_27>;
    TYPED_TEST_SUITE(svf_cuts, formats, );

    // @relation(CAT-SVF-DESIGN-035, scope=function)
    TEST(svf_spec, ItsOrderFollowsItsMembersAndSaysWhatItWas) {
        static_assert(svf_spec<float>{}.order == 0U, "of the type's own order");
        constexpr svf_spec<float> by_position{svf_response::highpass, 0.1f, 1.0f, 0.0f, 0.0f, 0.0f, 64U};
        static_assert(by_position.ramp_frames == 64U && by_position.order == 0U, "the seven members, by position");
        static_assert(svf_spec<float>{}.with_order(3U).order == 3U, "by name");
        static_assert(catenae::butterworth_spec{}.order == svf_spec<float>{}.order, "as a Butterworth's is");
    }

    // @relation(CAT-SVF-DESIGN-035, scope=function)
    TEST(svf_design, AnyCountOfSectionsToFourIsADesign) {
        each_order<4>([](auto n) {
            constexpr std::size_t sections = decltype(n)::value;
            static_assert(svf_design<float, sections>::sections == sections, "its sections");
            using stage = catenae::svf<q31, 2, sections>;
            static_assert(std::is_same<typename stage::design_type, svf_design<q31, sections>>::value, "the stage's");
            static_assert(sizeof(catenae::svf<double, 2, sections, catenae::svf_control::frequency>) <= 512, "held");
            static_assert(!catenae::holds_view<svf_design<float, sections>>::value, "its rows by value");
            static_assert(catenae::svf_rows<float, sections>{}.rows[sections - 1][2] == 1.0f, "a caller's rows");
        });
        // So a mailbox carries one.
        catenae::mailbox<svf_design<float, 3>> box;
        static_cast<void>(box);
    }

    /// A row's words as numbers.
    template <typename Row>
    std::array<double, 5> numbers_of(const Row& row) {
        const double          unit = std::is_integral<typename Row::value_type>::value ? 0x1p-26 : 1.0;
        std::array<double, 5> out{};
        for (std::size_t j = 0; j < 5; ++j) {
            out[j] = static_cast<double>(row[j]) * unit;
        }
        return out;
    }

    /// The rows of a cut of `order` at a resonance: one pole first where the order is odd, then the pairs of its
    /// Butterworth, sharpest last and scaled, then rows that pass their input, every one at the same `g`.
    template <typename S, std::size_t Sections>
    void expect_rows(const svf_design<S, Sections>& made, std::size_t order, svf_response response, double resonance) {
        const double near     = std::is_same<S, double>::value ? 1e-15 : 2e-7;
        const bool   highpass = response == svf_response::highpass;
        const double g        = numbers_of(made.rows()[0])[0];
        for (std::size_t s = 0; s < Sections; ++s) {
            SCOPED_TRACE(testing::Message() << "section " << s);
            const std::array<double, 5> row   = numbers_of(made.rows()[s]);
            const std::size_t           first = order % 2;
            const std::size_t           pairs = order / 2;
            EXPECT_EQ(row[0], g);
            if (s < first) {
                EXPECT_EQ(row, (highpass ? std::array<double, 5>{g, 2.0, 1.0, -1.0, -1.0}
                                         : std::array<double, 5>{g, 2.0, 0.0, 1.0, 1.0}));
            }
            else if (s - first < pairs) {
                // The pair's angle from the real axis: pi (2 i + 1) / (2 N) for an even N and pi (i + 1) / N.
                const double turn = cuts_support::k_pi * static_cast<double>(2 * (s - first) + 1 + first)
                                    / static_cast<double>(2 * order);
                const double k = 2.0 * std::cos(turn) * (s - first + 1 == pairs ? 1.0 - resonance : 1.0);
                EXPECT_NEAR(row[1], std::max(k, 0.01), near * 2.0);
                EXPECT_EQ(row[2], highpass ? 1.0 : 0.0);
                EXPECT_EQ(row[3], highpass ? -row[1] : 0.0);
                EXPECT_EQ(row[4], highpass ? -1.0 : 1.0);
            }
            else {
                EXPECT_EQ(row, (std::array<double, 5>{g, 2.0, 1.0, 0.0, 0.0}));
            }
        }
    }

    // @relation(CAT-SVF-DESIGN-005, CAT-SVF-DESIGN-036, scope=function)
    TYPED_TEST(svf_cuts, AnOrdersRowsAreItsPolesAndRowsThatPassTheirInput) {
        using sample = TypeParam;
        each_order<4>([](auto n) {
            constexpr std::size_t sections = decltype(n)::value;
            for (const svf_response response : k_responses) {
                for (const double resonance : {0.0, 0.5}) {
                    for (std::uint32_t order = 1; order <= 2 * sections; ++order) {
                        SCOPED_TRACE(testing::Message() << order << " of " << sections << " sections");
                        const auto made = svf_design<sample, sections>::from_spec(
                            cut<sample>(0.03, response, order).with_resonance(static_cast<real_of<sample>>(resonance)));
                        ASSERT_TRUE(made.has_value());
                        expect_rows(*made, order, response, resonance);
                    }
                    if constexpr (sections > 1) { // and the type's own order with none named
                        const auto own = svf_design<sample, sections>::from_spec(
                            cut<sample>(0.03, response, 0U).with_resonance(static_cast<real_of<sample>>(resonance)));
                        ASSERT_TRUE(own.has_value());
                        expect_rows(*own, 2 * sections, response, resonance);
                    }
                }
            }
        });
    }

    /// The statuses a spec with an order comes back with, of a type of `Sections`.
    template <typename S, std::size_t Sections>
    void expect_statuses() {
        using real                = real_of<S>;
        using design              = svf_design<S, Sections>;
        const svf_spec<S> good    = svf_spec<S>{}.with_frequency(static_cast<real>(0.1));
        const auto        none    = std::numeric_limits<real>::quiet_NaN();
        const auto        above   = static_cast<std::uint32_t>(2 * Sections + 1);
        const auto        refused = [](const svf_spec<S>& spec) { return design::from_spec(spec).error(); };
        EXPECT_TRUE(design::from_spec(good.with_order(1U)).has_value());
        EXPECT_TRUE(design::from_spec(good.with_order(above - 1U)).has_value());
        EXPECT_EQ(refused(good.with_order(above)), status::out_of_range);
        EXPECT_EQ(refused(good.with_order(std::numeric_limits<std::uint32_t>::max())), status::out_of_range);
        // A bad argument is said before one out of range, and no cut before either.
        EXPECT_EQ(refused(good.with_order(above).with_frequency(none)), status::invalid_argument);
        EXPECT_EQ(refused(good.with_order(above).with_response(static_cast<svf_response>(10))),
                  status::invalid_argument);
        for (unsigned r = 2; r < 10; ++r) {
            const auto other = good.with_response(static_cast<svf_response>(r));
            EXPECT_EQ(refused(other.with_order(1U)), status::unsupported) << r;
            EXPECT_EQ(refused(other.with_order(above)), status::unsupported) << r;
        }
        for (const svf_response response : k_responses) {
            const auto either = good.with_response(response).with_order(1U);
            EXPECT_EQ(refused(either.with_resonance(none)), status::invalid_argument);
            EXPECT_EQ(refused(either.with_resonance(static_cast<real>(1.01))), status::out_of_range);
            EXPECT_EQ(refused(either.with_frequency(catenae::svf_min_frequency<S> * static_cast<real>(0.99))),
                      status::out_of_range);
            EXPECT_EQ(refused(either.with_ramp_frames(16777217U)), status::out_of_range);
        }
    }

    // @relation(CAT-SVF-DESIGN-009, CAT-SVF-DESIGN-036, scope=function)
    TYPED_TEST(svf_cuts, AnOrderAboveItsTypesIsOutOfRangeAndOfAnotherResponseUnsupported) {
        each_order<4>([](auto n) { expect_statuses<TypeParam, decltype(n)::value>(); });
    }

    // @relation(CAT-SVF-DESIGN-010, CAT-SVF-DESIGN-036, scope=function)
    TYPED_TEST(svf_cuts, QIsNotReadWithAnOrder) {
        using sample = TypeParam;
        using real   = real_of<sample>;
        for (const svf_response response : k_responses) {
            const auto spec = cut<sample>(0.03, response, 2U);
            const auto made = svf_design<sample, 1>::from_spec(spec);
            ASSERT_TRUE(made.has_value());
            for (const real q : {std::numeric_limits<real>::quiet_NaN(), real{0}, real{-3}, real{30}}) {
                const auto other = svf_design<sample, 1>::from_spec(
                    spec.with_q(q).with_position(std::numeric_limits<real>::quiet_NaN()));
                ASSERT_TRUE(other.has_value());
                EXPECT_EQ(other->rows(), made->rows());
                rows_support::expect_same_numbers(*other, *made);
            }
        }
    }

    /// How far the magnitudes a format's words read are from the formula's, over every corner.
    template <typename S, std::size_t Sections>
    double beside_the_formula(std::uint32_t order, std::size_t corners) {
        double most = 0.0;
        for (const real_of<S> corner : corners_of<S>(corners, order)) {
            for (const svf_response response : k_responses) {
                const bool highpass = response == svf_response::highpass;
                const auto design =
                    svf_design<S, Sections>::from_spec(cut<S>(0.0, response, order).with_frequency(corner));
                EXPECT_TRUE(design.has_value()) << order << " at " << static_cast<double>(corner);
                if (!design) {
                    continue;
                }
                const double at_corner = static_cast<double>(corner);
                const double t         = std::tan(cuts_support::k_pi * at_corner);
                for (const double at : {0.0, 0.1, 0.5, 0.9, 1.0, 1.1, 2.0, 10.0, 1e300}) {
                    const double f    = at > 1e299 ? 0.5 : std::atan(at * t) / cuts_support::k_pi;
                    const auto   h    = catenae::response_at(*design, f);
                    const double want = std::sqrt(cuts_support::butterworth_power(order, highpass, at_corner, f));
                    most              = std::max(most, std::fabs(std::hypot(h.re, h.im) - want));
                }
            }
        }
        return most;
    }

    // Every order of every type, at corners from the format's lowest to the highest it makes the order at.
    // @relation(CAT-SVF-DESIGN-004, CAT-SVF-DESIGN-036, scope=function)
    TYPED_TEST(svf_cuts, ItsWordsAreTheButterworthsWhereverTheFormatMakesIt) {
        using sample = TypeParam;
        double most  = 0.0;
        std::printf("the magnitude's distance from the formula's, orders 1 to 8 of four sections:");
        for (std::uint32_t order = 1; order <= 8; ++order) {
            const double d = beside_the_formula<sample, 4>(order, k_corners);
            std::printf(" %.2g", d);
            most = std::max(most, d);
        }
        each_order<3>([&most](auto n) {
            constexpr std::size_t sections = decltype(n)::value;
            most                           = std::max(most, beside_the_formula<sample, sections>(2 * sections, 5));
            most                           = std::max(most, beside_the_formula<sample, sections>(2 * sections - 1, 5));
        });
        std::printf("; the most of every type %.3g\n", most);
        EXPECT_LT(most, k_from_the_formula<sample>);
    }

    /// The corner furthest from the formula of those a wide run drew (tools/cuts/svf_distance.cpp, `50000 1`), a
    /// design's and a control's of a design over the format's range: each order 8, where the reading was the most.
    struct worst_found {
        svf_response response;
        double       corner;
        double       controlled; // a low-pass's in every format
    };
    template <typename S>
    constexpr worst_found k_worst =
        std::is_same<S, float>::value
            ? worst_found{svf_response::lowpass, 0.49989190697669983, 0.49989071488380432}
            : (std::is_same<S, double>::value
                   ? worst_found{svf_response::lowpass, 0.49998950009301851, 0.49998950009301851}
                   : (std::is_same<S, q15>::value
                          ? worst_found{svf_response::highpass, 0.00010036354069598019, 0.4}
                          : worst_found{svf_response::highpass, 0.48997789621353149, 0.48992466926574707}));

    /// How far a magnitude is from the formula's near a corner, the most over its passband and a little above.
    template <typename At>
    double near_the_corner(const At& at, svf_response response, double corner) {
        double       most = 0.0;
        const double t    = std::tan(cuts_support::k_pi * corner);
        for (const double x : {0.8, 0.9, 0.95, 1.0, 1.05, 1.1, 1.25}) {
            const double f = std::atan(x * t) / cuts_support::k_pi;
            const auto   h = at(f);
            const double want =
                std::sqrt(cuts_support::butterworth_power(8, response == svf_response::highpass, corner, f));
            most = std::max(most, std::fabs(std::hypot(h.re, h.im) - want));
        }
        return most;
    }

    // @relation(CAT-SVF-DESIGN-036, CAT-SVF-CONTROLLED-DESIGN-013, scope=function)
    TYPED_TEST(svf_cuts, TheWorstCornersAWideRunFoundAreWithinTheBound) {
        using sample      = TypeParam;
        using real        = real_of<sample>;
        const auto found  = k_worst<sample>;
        const auto design = svf_design<sample, 4>::from_spec(cut<sample>(found.corner, found.response, 8U));
        ASSERT_TRUE(design.has_value());
        const double designed = near_the_corner([&design](double f) { return catenae::response_at(*design, f); },
                                                found.response, found.corner);
        const auto   at       = svf_cuts_support::control_of<sample>(found.controlled);
#if defined(CATENAE_TEST_EMULATED) // a fixed-point design over the whole range counts its sums for minutes there
        const real lowest = static_cast<real>(0.005);
#else
        const real lowest = catenae::svf_min_frequency<sample>;
#endif
        const auto made = svf_controlled_design<sample, 4>::from_spec(
            cut<sample>(0.01, svf_response::lowpass, 8U),
            {lowest, std::is_same<sample, q15>::value ? static_cast<real>(0.4) : catenae::svf_max_frequency<sample>});
        ASSERT_TRUE(made.has_value());
        const double controlled =
            near_the_corner([&made, at](double f) { return catenae::response_at(*made, catenae::at_control(at), f); },
                            svf_response::lowpass, svf_cuts_support::corner_of<sample>(at));
        std::printf("at the worst corners a wide run found: %.3g designed, %.3g under a control\n", designed,
                    controlled);
        EXPECT_LT(designed, k_from_the_formula<sample>);
        EXPECT_LT(controlled, k_from_the_formula<sample>);
#if defined(__GLIBC__) // where the wide run was made
        EXPECT_GT(designed, 0.3 * k_from_the_formula<sample>);
#endif
    }

    /// The gain at its corner of a cut at a resonance of a half, in dB, from its words.
    template <typename S>
    double at_half_resonance(std::uint32_t order, svf_response response, double corner) {
        const auto made =
            svf_design<S, 4>::from_spec(cut<S>(corner, response, order).with_resonance(static_cast<real_of<S>>(0.5)));
        EXPECT_TRUE(made.has_value());
        const auto h = catenae::response_at(*made, static_cast<double>(static_cast<real_of<S>>(corner)));
        return cuts_support::decibels(std::hypot(h.re, h.im));
    }

    // @relation(CAT-SVF-DESIGN-036, scope=function)
    TYPED_TEST(svf_cuts, AResonanceOfAHalfLiftsTheCornerThreeDecibelsAtEveryOrderButOne) {
        using sample = TypeParam;
        for (const svf_response response : k_responses) {
            for (const double corner : {0.01, 0.2}) {
                for (std::uint32_t order = 1; order <= 8; ++order) {
                    EXPECT_NEAR(at_half_resonance<sample>(order, response, corner), order == 1 ? -3.0103 : 3.0103, 1e-3)
                        << order << " at " << corner;
                }
            }
        }
    }

    /// An order asked of a type of `Sections` beside its own type's: the same rows, the same numbers.
    template <typename S, std::size_t Order, std::size_t Sections>
    void expect_its_own_types(std::size_t corners, int& made, int& refused) {
        constexpr std::size_t own_sections = (Order + 1) / 2;
        for (const real_of<S> corner : corners_of<S>(corners, 0U)) {
            for (const svf_response response : k_responses) {
                for (const double resonance : {0.0, 0.5}) {
                    const auto spec = cut<S>(0.0, response, static_cast<std::uint32_t>(Order))
                                          .with_frequency(corner)
                                          .with_resonance(static_cast<real_of<S>>(resonance))
                                          .with_ramp_frames(7U);
                    const auto own  = svf_design<S, own_sections>::from_spec(spec);
                    const auto wide = svf_design<S, Sections>::from_spec(spec);
                    SCOPED_TRACE(testing::Message() << Order << " of " << Sections << " sections at "
                                                    << static_cast<double>(corner) << ", resonance " << resonance);
                    ASSERT_EQ(own.has_value(), wide.has_value());
                    if (!own) {
                        ++refused;
                        EXPECT_EQ(own.error(), wide.error());
                        continue;
                    }
                    ++made;
                    for (std::size_t s = 0; s < own_sections; ++s) {
                        EXPECT_EQ(wide->rows()[s], own->rows()[s]);
                        EXPECT_EQ(wide->derived()[s], own->derived()[s]);
                    }
                    EXPECT_EQ(wide->ramp_frames(), 7U);
                    rows_support::expect_same_numbers(*wide, *own);
                    if (Order % 2 == 0 && Order > 2) { // the type's own order, unnamed
                        const auto unnamed = svf_design<S, own_sections>::from_spec(spec.with_order(0U));
                        ASSERT_TRUE(unnamed.has_value());
                        EXPECT_EQ(unnamed->rows(), own->rows());
                        rows_support::expect_same_numbers(*unnamed, *own);
                    }
                }
            }
        }
    }

    // At resonances of 0 and a half, where a fixed-point format makes an order in every type or in none.
    // @relation(CAT-SVF-DESIGN-037, scope=function)
    TYPED_TEST(svf_cuts, AnOrderInTheSpecHasItsOwnTypesNumbers) {
        int made    = 0;
        int refused = 0;
        each_order<8>([&made, &refused](auto n) {
            constexpr std::size_t order   = decltype(n)::value;
            constexpr std::size_t corners = k_fixed<TypeParam> ? std::min<std::size_t>(k_corners - 1, 9) : k_corners;
            expect_its_own_types<TypeParam, order, 4>(corners, made, refused);
#if !defined(CATENAE_TEST_EMULATED)
            if constexpr (order <= 6) {
                expect_its_own_types<TypeParam, order, 3>(5, made, refused);
            }
            if constexpr (order <= 4) {
                expect_its_own_types<TypeParam, order, 2>(5, made, refused);
            }
#endif
        });
        std::printf("%d designs of an order in the spec made, %d refused\n", made, refused);
        EXPECT_GT(made, 0);
    }

    // The rows a designer made in its own type, given back in S: an odd order's first row and the rows that pass their
    // input among them.
    // @relation(CAT-SVF-ROWS-007, CAT-SVF-ROWS-008, scope=function)
    TYPED_TEST(svf_cuts, ACutsRowsGiveItsDesignBack) {
        using sample   = TypeParam;
        using real     = real_of<sample>;
        using exact_in = svf_design<real, 4>;
        int made       = 0;
        int wider      = 0;
        for (const real corner :
             corners_of<sample>(k_fixed<sample> ? std::min<std::size_t>(k_corners, 7) : k_corners, 0U)) {
            for (const svf_response response : k_responses) {
                for (std::uint32_t order = 1; order <= 8; ++order) {
                    const auto asked  = cut<sample>(0.0, response, order).with_frequency(corner);
                    const auto wanted = svf_design<sample, 4>::from_spec(asked);
                    const auto exact  = exact_in::from_spec(cut<real>(0.0, response, order).with_frequency(corner));
                    ASSERT_TRUE(exact.has_value());
                    catenae::svf_rows<sample, 4> rows;
                    rows.rows                = exact->rows();
                    rows.band                = catenae::latency_band::passband;
                    rows.reference_frequency = response == svf_response::highpass ? static_cast<real>(0.5) : real{0};
                    const auto back          = svf_design<sample, 4>::from_rows(rows);
                    SCOPED_TRACE(testing::Message() << order << " at " << static_cast<double>(corner));
                    if (!wanted || wanted->tail_frames() >= 2147483648U) { // a tail a chain would stop on
                        EXPECT_FALSE(back.has_value());
                        continue;
                    }
                    ASSERT_TRUE(back.has_value());
                    ++made;
                    EXPECT_EQ(back->rows(), wanted->rows());
                    EXPECT_EQ(back->derived(), wanted->derived());
                    EXPECT_EQ(back->latency().nominal, wanted->latency().nominal);
                    EXPECT_EQ(back->latency().deviation, wanted->latency().deviation);
                    EXPECT_EQ(back->tail_frames(), wanted->tail_frames());
                    EXPECT_EQ(back->practical_tail_frames(), wanted->practical_tail_frames());
                    // A caller's rows that pass their input are in the residue, where in fixed point they round.
                    const float more = back->flush_residue() - wanted->flush_residue();
                    wider += more > 0.0f ? 1 : 0;
                    EXPECT_GE(more, 0.0f);
                    EXPECT_LE(more, (std::is_same<sample, q15>::value && order < 7 ? 0x1p-15f : 0.0f));
                }
            }
        }
        std::printf("%d cuts' rows given back, %d with a residue of one more\n", made, wider);
        EXPECT_GT(made, 0);
    }

    /// The residue, in q15's last bits, that a caller's float rows of a cut state in q15.
    template <std::size_t Sections>
    float residue_from_rows(const typename svf_design<float, Sections>::table_type& words, svf_response response) {
        catenae::svf_rows<q15, Sections> rows;
        rows.rows                = words;
        rows.band                = catenae::latency_band::passband;
        rows.reference_frequency = response == svf_response::highpass ? 0.5f : 0.0f;
        const auto made          = svf_design<q15, Sections>::from_rows(rows);
        EXPECT_TRUE(made.has_value());
        return made.has_value() ? made->flush_residue() * 32768.0f : -1.0f;
    }

    // In q15 a section that passes its input rounds it to its state's word again, and a caller's rows count that
    // where from_spec() does not: a residue at the edge of a whole step is then one of the last bit more. The words
    // are from_spec()'s in float, of a high-pass of order 5 at 0.000261294161 and a resonance of 0.9 and of a
    // low-pass of order 4 at 0.000827341108 and 0.5, written down so that no maths library moves them; and along the
    // corners no cut states two more.
    // @relation(CAT-SVF-ROWS-012, scope=function)
    TEST(svf_cut_rows, AQ15OrdersRowsCanStateAResidueOfOneMore) {
        constexpr float                g_high  = 0.000820879999f;
        constexpr std::array<float, 5> pole    = {g_high, 2.0f, 1.0f, -1.0f, -1.0f};
        constexpr std::array<float, 5> wide    = {g_high, 1.61803401f, 1.0f, -1.61803401f, -1.0f};
        constexpr std::array<float, 5> sharp   = {g_high, 0.0618034154f, 1.0f, -0.0618034154f, -1.0f};
        constexpr std::array<float, 5> passing = {g_high, 2.0f, 1.0f, 0.0f, 0.0f};
        EXPECT_EQ(residue_from_rows<3>({{pole, wide, sharp}}, svf_response::highpass), 58.0f);
        EXPECT_EQ(residue_from_rows<4>({{pole, wide, sharp, passing}}, svf_response::highpass), 59.0f);

        constexpr float                g_low = 0.00259917462f;
        constexpr std::array<float, 5> first = {g_low, 1.84775901f, 0.0f, 0.0f, 1.0f};
        constexpr std::array<float, 5> last  = {g_low, 0.382683426f, 0.0f, 0.0f, 1.0f};
        constexpr std::array<float, 5> idle  = {g_low, 2.0f, 1.0f, 0.0f, 0.0f};
        EXPECT_EQ(residue_from_rows<2>({{first, last}}, svf_response::lowpass), 2.0f);
        EXPECT_EQ(residue_from_rows<4>({{first, last, idle, idle}}, svf_response::lowpass), 3.0f);

#if defined(CATENAE_TEST_EMULATED) // the highest of four, whose designs are the quickest to count
        constexpr int corners = 4;
        constexpr int from    = 3;
#else
        constexpr int corners = 40;
        constexpr int from    = 0;
#endif
        for (int i = from; i < corners; ++i) {
            const auto corner = static_cast<float>(1e-3 * std::pow(10.0, static_cast<double>(i) / corners));
            for (const svf_response response : k_responses) {
                const auto asked = [corner, response](auto spec) {
                    return spec.with_response(response).with_frequency(corner).with_order(5U).with_resonance(0.9f);
                };
                const auto wanted = svf_design<q15, 4>::from_spec(asked(svf_spec<q15>{}));
                const auto exact  = svf_design<float, 4>::from_spec(asked(svf_spec<float>{}));
                ASSERT_TRUE(wanted.has_value() && exact.has_value());
                const float more = residue_from_rows<4>(exact->rows(), response) - wanted->flush_residue() * 32768.0f;
                EXPECT_GE(more, 0.0f) << static_cast<double>(corner);
                EXPECT_LE(more, 1.0f) << static_cast<double>(corner);
            }
        }
    }

    // --- A range of corners ------------------------------------------------------------------------

    /// A controlled cut's magnitudes at a control, from the words that run there, beside the formula.
    template <typename S, std::size_t Sections>
    double controlled_beside_the_formula(std::uint32_t order, svf_response response) {
        using real        = real_of<S>;
        const double low  = k_fixed<S> ? 1e-3 : 1.001 * static_cast<double>(catenae::svf_min_frequency<S>);
        const double high = k_fixed<S> ? 0.4 : 0.999 * static_cast<double>(catenae::svf_max_frequency<S>);
        const auto   made = svf_controlled_design<S, Sections>::from_spec(
            cut<S>(0.05, response, order),
            catenae::svf_control_range<S>{static_cast<real>(low), static_cast<real>(high)});
        EXPECT_TRUE(made.has_value()) << order;
        if (!made) {
            return 1.0;
        }
        double most = 0.0;
        for (std::size_t i = 0; i < k_corners; ++i) {
            const double turn   = static_cast<double>(i) / static_cast<double>(k_corners - 1);
            const auto   at     = svf_cuts_support::control_of<S>(low * std::pow(high / low, turn));
            const double corner = svf_cuts_support::corner_of<S>(at);
            const double t      = std::tan(cuts_support::k_pi * corner);
            for (const double x : {0.25, 1.0, 4.0}) {
                const double f = std::atan(x * t) / cuts_support::k_pi;
                const auto   h = catenae::response_at(*made, catenae::at_control(at), f);
                const double want =
                    std::sqrt(cuts_support::butterworth_power(order, response == svf_response::highpass, corner, f));
                most = std::max(most, std::fabs(std::hypot(h.re, h.im) - want));
            }
        }
        return most;
    }

    // @relation(CAT-SVF-CONTROLLED-DESIGN-013, scope=function)
    TYPED_TEST(svf_cuts, UnderAControlAnOrderIsItsButterworthAtEveryCorner) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::uint32_t step = 3; // orders 1, 4 and 7
#else
        constexpr std::uint32_t step = 1;
#endif
        double most = 0.0;
        for (const svf_response response : k_responses) {
            for (std::uint32_t order = 1; order <= 8; order += step) {
                most = std::max(most, controlled_beside_the_formula<sample, 4>(order, response));
#if !defined(CATENAE_TEST_EMULATED)
                if (order <= 6) {
                    most = std::max(most, controlled_beside_the_formula<sample, 3>(order, response));
                }
#endif
            }
        }
        std::printf("under a control, orders 1 to 8: within %.3g of the formula at every corner\n", most);
        EXPECT_LT(most, k_from_the_formula<sample>);
    }

    /// An order's controlled design asked of four sections beside its own type's, over one range.
    template <typename S, std::size_t Order>
    void expect_its_own_range(svf_response response, double low, double rest, double high) {
        using real       = real_of<S>;
        const auto spec  = cut<S>(rest, response, static_cast<std::uint32_t>(Order));
        const auto range = catenae::svf_control_range<S>{static_cast<real>(low), static_cast<real>(high)};
        const auto own   = svf_controlled_design<S, (Order + 1) / 2>::from_spec(spec, range);
        const auto wide  = svf_controlled_design<S, 4>::from_spec(spec, range);
        SCOPED_TRACE(testing::Message() << Order << " over " << low << " to " << high);
        ASSERT_TRUE(own.has_value() && wide.has_value());
        EXPECT_EQ(wide->lowest(), own->lowest());
        EXPECT_EQ(wide->highest(), own->highest());
        EXPECT_EQ(wide->rest(), own->rest());
        rows_support::expect_same_numbers(*wide, *own);
        rows_support::expect_same_numbers(wide->design(), own->design());
    }

    // @relation(CAT-SVF-CONTROLLED-DESIGN-013, scope=function)
    TYPED_TEST(svf_cuts, OverARangeAnOrderHasItsOwnTypesNumbers) {
        using sample = TypeParam;
        each_order<8>([](auto n) {
            constexpr std::size_t order = decltype(n)::value;
            for (const svf_response response : k_responses) {
#if !defined(CATENAE_TEST_EMULATED)
                expect_its_own_range<sample, order>(response, 0.001, 0.02, 0.1);
#endif
                expect_its_own_range<sample, order>(response, 0.05, 0.05, 0.4);
                expect_its_own_range<sample, order>(response, 0.0, 0.2, 0.0); // one point
            }
        });
    }

    // @relation(CAT-SVF-CONTROLLED-DESIGN-013, scope=function)
    TYPED_TEST(svf_cuts, OverARangeAnOrderIsRefusedAsItsSpecIs) {
        using sample     = TypeParam;
        using real       = real_of<sample>;
        using design     = svf_controlled_design<sample, 3>;
        const auto range = catenae::svf_control_range<sample>{static_cast<real>(0.01), static_cast<real>(0.2)};
        const auto good  = cut<sample>(0.1, svf_response::lowpass, 5U);
        EXPECT_TRUE(design::from_spec(good, range).has_value());
        EXPECT_EQ(design::from_spec(good.with_order(7U), range).error(), status::out_of_range);
        EXPECT_EQ(design::from_spec(good.with_response(svf_response::notch), range).error(), status::unsupported);
    }

} // namespace
