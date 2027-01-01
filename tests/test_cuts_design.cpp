/// @file test_cuts_design.cpp
/// @brief The Butterworth cuts' designs (include/catenae/biquad_design.h): every order, both responses, an
/// order in the spec beside its own type, and the reading beside the formula.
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
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/biquad_rows.h"
#include "catenae/latency_band.h"
#include "catenae/mailbox.h"
#include "catenae/ramped_biquad.h"
#include "catenae/response.h"
#include "catenae/table_view.h"
#include "cuts_support.h"
#include "rows_support.h"

namespace {

    using catenae::biquad_design;
    using catenae::butterworth_design;
    using catenae::butterworth_response;
    using catenae::butterworth_spec;
    using catenae::min_frequency;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::status;
    using cuts_support::each_order;

    constexpr std::array<butterworth_response, 2> k_responses = {butterworth_response::lowpass,
                                                                 butterworth_response::highpass};

    /// The corners a test takes of a format's range: fewer on an emulated core.
#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t k_corners = 3;
#else
    constexpr std::size_t k_corners = 41;
#endif

    template <typename S>
    class butterworth_cuts : public ::testing::Test {};

    using formats = ::testing::Types<float, double, q15, q31, q4_27>;
    TYPED_TEST_SUITE(butterworth_cuts, formats, );

    /// A row's words as numbers.
    template <typename Row>
    std::array<double, 5> numbers_of(const Row& row) {
        const double          unit = std::is_integral<typename Row::value_type>::value ? 0x1p-30 : 1.0;
        std::array<double, 5> out{};
        for (std::size_t j = 0; j < 5; ++j) {
            out[j] = static_cast<double>(row[j]) * unit;
        }
        return out;
    }

    constexpr std::array<double, 5> k_idle = {1.0, 0.0, 0.0, 0.0, 0.0};

    // @relation(CAT-BIQUAD-DESIGN-016, scope=function)
    TEST(butterworth_spec, ItsNewMembersFollowItsCutoffAndSayWhatItWas) {
        static_assert(butterworth_spec{}.response == butterworth_response::lowpass, "a low-pass");
        static_assert(butterworth_spec{}.order == 0U, "of the type's own order");
        static_assert(butterworth_spec{0.1}.response == butterworth_response::lowpass, "a cutoff alone, by position");
        static_assert(butterworth_spec{0.1}.order == 0U, "a cutoff alone, by position");
        constexpr butterworth_spec named =
            butterworth_spec{}.with_cutoff(0.01).with_response(butterworth_response::highpass).with_order(3U);
        static_assert(named.response == butterworth_response::highpass && named.order == 3U, "by name");
        EXPECT_EQ(named.cutoff, 0.01);
        static_assert(!std::is_convertible<butterworth_response, int>::value, "scoped");
        static_assert(std::is_same<std::underlying_type_t<butterworth_response>, std::uint8_t>::value, "a byte");
    }

    // @relation(CAT-BIQUAD-DESIGN-016, scope=function)
    TEST(butterworth_design, AnOrderTakesASectionForEveryTwoPoles) {
        each_order<16>([](auto n) {
            constexpr std::size_t order = decltype(n)::value;
            static_assert(butterworth_design<float, order>::design_type::sections == (order + 1) / 2, "sections");
            static_assert(butterworth_design<float, order>::order == order, "its order");
            using stage = catenae::butterworth<float, 2, order>;
            static_assert(std::is_same<typename stage::design_type, biquad_design<float, (order + 1) / 2>>::value,
                          "the stage's");
            using ramped = catenae::ramped_butterworth<float, 2, order>;
            static_assert(std::is_same<typename ramped::filter_type, typename stage::design_type>::value,
                          "the ramped stage's");
            static_assert(!catenae::holds_view<typename stage::design_type>::value, "its rows by value");
            static_assert(!catenae::holds_view<typename ramped::design_type>::value, "its rows by value");
        });
        // So a mailbox carries one.
        catenae::mailbox<butterworth_design<float, 3>::design_type>             plain;
        catenae::mailbox<catenae::ramped_butterworth<float, 2, 3>::design_type> ramped;
        static_cast<void>(plain);
        static_cast<void>(ramped);
    }

    /// The rows of a cut of `order`: a section of one pole first where the order is odd, its b2 and a2
    /// zeros, and then the pairs, each further out than the last.
    template <typename Design>
    void expect_one_pole_first(const Design& made, std::size_t order, butterworth_response response) {
        double inside = -1.0;
        for (std::size_t s = 0; s < made.table().size(); ++s) {
            const std::array<double, 5> row = numbers_of(made.table()[s]);
            const bool                  one = order % 2 == 1 && s == 0;
            EXPECT_EQ(std::fpclassify(row[4]) == FP_ZERO, one) << "section " << s;
            EXPECT_EQ(std::fpclassify(row[2]) == FP_ZERO, one) << "section " << s;
            const double radius = one ? std::fabs(row[3]) : std::sqrt(row[4]);
            EXPECT_GT(radius, inside) << "section " << s;
            inside = radius;
            // A cut's zeros stand at Nyquist, or at DC: in fixed point the numerator sums to nothing there.
            const double turned = response == butterworth_response::highpass ? 1.0 : -1.0;
            if (std::is_integral<typename Design::coefficient_type>::value) {
                EXPECT_EQ(row[0] + turned * row[1] + row[2], 0.0) << "section " << s;
            }
        }
    }

    // @relation(CAT-BIQUAD-DESIGN-016, scope=function)
    TYPED_TEST(butterworth_cuts, AnOddOrdersFirstRowIsOnePoleAlone) {
        each_order<16>([](auto n) {
            constexpr std::size_t order = decltype(n)::value;
            for (const double corner : cuts_support::corners(min_frequency<TypeParam>, 5)) {
                for (const butterworth_response response : k_responses) {
                    SCOPED_TRACE(testing::Message() << order << " at " << corner);
                    const auto made = butterworth_design<TypeParam, order>::from_spec({corner, response});
                    ASSERT_TRUE(made.has_value());
                    expect_one_pole_first(*made, order, response);
                }
            }
        });
    }

    /// The five statuses a spec of a type comes back with.
    template <typename S, std::size_t Order>
    void expect_statuses() {
        using design = butterworth_design<S, Order>;
        const butterworth_spec good{0.1};
        const auto             refused = [](const butterworth_spec& spec) { return design::from_spec(spec).error(); };
        const auto             above   = static_cast<std::uint32_t>(Order + 1);
        EXPECT_TRUE(design::from_spec(good).has_value());
        EXPECT_TRUE(design::from_spec(good.with_order(static_cast<std::uint32_t>(Order))).has_value());
        EXPECT_TRUE(design::from_spec(good.with_order(1U)).has_value());
        EXPECT_EQ(refused(good.with_order(above)), status::out_of_range);
        EXPECT_EQ(refused(good.with_order(std::numeric_limits<std::uint32_t>::max())), status::out_of_range);
        EXPECT_EQ(refused(good.with_response(static_cast<butterworth_response>(2))), status::invalid_argument);
        // A bad argument is said before one out of range.
        EXPECT_EQ(refused(good.with_response(static_cast<butterworth_response>(2)).with_order(above)),
                  status::invalid_argument);
        for (const butterworth_response response : k_responses) {
            const butterworth_spec either = good.with_response(response);
            EXPECT_EQ(refused(either.with_cutoff(std::numeric_limits<double>::quiet_NaN())), status::invalid_argument);
            EXPECT_EQ(refused(either.with_cutoff(std::numeric_limits<double>::infinity()).with_order(above)),
                      status::invalid_argument);
            EXPECT_EQ(refused(either.with_cutoff(0.999 * min_frequency<S>)), status::out_of_range);
            EXPECT_EQ(refused(either.with_cutoff(0.5 - 0.999 * min_frequency<S>)), status::out_of_range);
        }
    }

    // @relation(CAT-BIQUAD-DESIGN-017, scope=function)
    TYPED_TEST(butterworth_cuts, AnOrderAboveItsTypesIsOutOfRange) {
        each_order<16>([](auto n) { expect_statuses<TypeParam, decltype(n)::value>(); });
    }

    /// How far the magnitudes a format's words read are from the formula's, the largest gain 1: over every
    /// corner, and over those from 1e-3 of the rate to 1/2 less it.
    struct distance {
        double anywhere = 0.0;
        double inside   = 0.0;
    };

    template <typename S, std::size_t Order>
    distance beside_the_formula() {
        distance d;
        for (const double corner : cuts_support::corners(min_frequency<S>, k_corners)) {
            for (const butterworth_response response : k_responses) {
                const bool highpass = response == butterworth_response::highpass;
                const auto design   = butterworth_design<S, Order>::from_spec({corner, response});
                EXPECT_TRUE(design.has_value()) << Order << " at " << corner;
                if (!design) {
                    continue;
                }
                const double t = std::tan(cuts_support::k_pi * corner);
                for (const double at : {0.0, 0.1, 0.5, 0.9, 1.0, 1.1, 2.0, 10.0, 1e300}) {
                    const double f    = at > 1e299 ? 0.5 : std::atan(at * t) / cuts_support::k_pi;
                    const auto   h    = catenae::response_at(*design, f);
                    const double want = std::sqrt(cuts_support::butterworth_power(Order, highpass, corner, f));
                    const double off  = std::fabs(std::hypot(h.re, h.im) - want);
                    d.anywhere        = std::max(d.anywhere, off);
                    if (corner >= 1e-3 && corner <= 0.499) {
                        d.inside = std::max(d.inside, off);
                    }
                }
            }
        }
        return d;
    }

    // The words of every cut beside the formula, at every corner from the format's lowest to its highest: the
    // formats differ by what their words round. Float's are another filter at its lowest, which is a limit.
    // @relation(CAT-BIQUAD-DESIGN-002, CAT-BIQUAD-DESIGN-016, CAT-BIQUAD-024, scope=function)
    TYPED_TEST(butterworth_cuts, ItsWordsAreTheButterworthsWhereverTheFormatMakesIt) {
        using sample = TypeParam;
        distance most;
        std::printf("the magnitude's distance from the formula's, orders 1 to 16:");
        each_order<16>([&most](auto n) {
            const distance d = beside_the_formula<sample, decltype(n)::value>();
            std::printf(" %.2g", d.anywhere);
            most.anywhere = std::max(most.anywhere, d.anywhere);
            most.inside   = std::max(most.inside, d.inside);
        });
        std::printf("; the most %.3g, and from 1e-3 of the rate %.3g\n", most.anywhere, most.inside);
        struct bounds {
            double anywhere;
            double inside;
        };
        const bounds within = std::is_same<sample, float>::value    ? bounds{0.4, 6e-3}
                              : std::is_same<sample, double>::value ? bounds{2e-7, 1e-10}
                              : std::is_same<sample, q15>::value    ? bounds{1e-4, 1e-4}
                                                                    : bounds{8e-3, 1e-4};
        EXPECT_LT(most.anywhere, within.anywhere);
        EXPECT_LT(most.inside, within.inside);
    }

    /// An order asked of a larger type beside its own: the same rows, the same numbers.
    template <typename S, std::size_t Order, std::size_t Type>
    void expect_its_own_types(int& made, int& refused) {
        for (const double corner : cuts_support::corners(min_frequency<S>, k_corners)) {
            for (const butterworth_response response : k_responses) {
                const auto own  = butterworth_design<S, Order>::from_spec({corner, response});
                const auto wide = butterworth_design<S, Type>::from_spec(
                    butterworth_spec{corner, response}.with_order(static_cast<std::uint32_t>(Order)));
                ASSERT_EQ(own.has_value(), wide.has_value()) << Order << " of " << Type << " at " << corner;
                if (!own) {
                    ++refused;
                    EXPECT_EQ(own.error(), wide.error());
                    continue;
                }
                ++made;
                for (std::size_t s = 0; s < wide->table().size(); ++s) {
                    if (s < own->table().size()) {
                        EXPECT_EQ(wide->table()[s], own->table()[s]) << Order << " of " << Type << " at " << corner;
                    }
                    else {
                        EXPECT_EQ(numbers_of(wide->table()[s]), k_idle);
                    }
                }
                EXPECT_EQ(wide->gain_shift(), own->gain_shift());
                EXPECT_EQ(wide->latency().nominal, own->latency().nominal);
                EXPECT_EQ(rows_support::bits_of(wide->latency().deviation),
                          rows_support::bits_of(own->latency().deviation));
                EXPECT_EQ(wide->tail_frames(), own->tail_frames()) << Order << " of " << Type << " at " << corner;
                EXPECT_EQ(wide->practical_tail_frames(), own->practical_tail_frames())
                    << Order << " of " << Type << " at " << corner;
                EXPECT_EQ(rows_support::bits_of(wide->flush_residue()), rows_support::bits_of(own->flush_residue()));
            }
        }
    }

    // @relation(CAT-BIQUAD-DESIGN-017, scope=function)
    TYPED_TEST(butterworth_cuts, AnOrderInTheSpecHasItsOwnTypesNumbers) {
        int made    = 0;
        int refused = 0;
        each_order<16>([&made, &refused](auto n) {
            constexpr std::size_t order = decltype(n)::value;
            expect_its_own_types<TypeParam, order, 16>(made, refused);
            if constexpr (order <= 8) {
                expect_its_own_types<TypeParam, order, 8>(made, refused);
            }
            if constexpr (order <= 3) {
                expect_its_own_types<TypeParam, order, 3>(made, refused);
            }
        });
        std::printf("%d designs of an order in the spec made, %d refused\n", made, refused);
        EXPECT_GT(made, 0);
        EXPECT_EQ(refused, 0);
    }

    // The rows of a design made in double, given back, are the design: an odd order's first row, and the rows at
    // the end that pass their input, among them.
    // @relation(CAT-BIQUAD-DESIGN-018, CAT-BIQUAD-ROWS-008, scope=function)
    TYPED_TEST(butterworth_cuts, ACutsRowsGiveItsDesignBack) {
        int made = 0;
        int gone = 0;
        for (const double corner : cuts_support::corners(min_frequency<TypeParam>, k_corners)) {
            for (const butterworth_response response : k_responses) {
                for (std::uint32_t order = 1; order <= 8; ++order) {
                    const butterworth_spec spec{corner, response, order};
                    const auto             wanted = butterworth_design<TypeParam, 8>::from_spec(spec);
                    const auto             exact  = butterworth_design<double, 8>::from_spec(spec);
                    ASSERT_TRUE(exact.has_value());
                    if (!wanted) {
                        ++gone;
                        continue;
                    }
                    const auto back = biquad_design<TypeParam, 4>::from_rows(
                        {exact->table(), response == butterworth_response::highpass ? 0.5 : 0.0,
                         catenae::latency_band::passband});
                    ASSERT_TRUE(back.has_value()) << order << " at " << corner;
                    ++made;
                    EXPECT_EQ(back->table(), wanted->table());
                    EXPECT_EQ(back->gain_shift(), wanted->gain_shift());
                    rows_support::expect_same_numbers(*back, *wanted);
                }
            }
        }
        std::printf("%d cuts' rows given back, %d refused by their designer\n", made, gone);
        EXPECT_GT(made, 0);
        EXPECT_EQ(gone, 0);
    }

} // namespace
