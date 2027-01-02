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

    /// The corners a test draws of each order, in each range.
#if defined(CATENAE_TEST_EMULATED)
    constexpr int k_draws = 3;
#else
    constexpr int k_draws = 250;
#endif

    /// The most a cut's magnitude stands from the formula's, over `k_draws` corners from `lowest` to 1/2 less it
    /// and those two, every order and both responses: what `catenae_cut_distance` (tools/cuts) runs wider.
    template <typename S>
    double most_from_the_formula(double lowest) {
        double most = 0.0;
        each_order<16>([&most, lowest](auto n) {
            constexpr std::size_t       order = decltype(n)::value;
            cuts_support::corner_source source(lowest, 1000 + order);
            double                      own = 0.0;
            for (int i = -2; i < k_draws; ++i) {
                const double corner = i == -2 ? lowest : i == -1 ? 0.5 - lowest : source.next();
                for (const butterworth_response response : k_responses) {
                    const auto design = butterworth_design<S, order>::from_spec({corner, response});
                    ASSERT_TRUE(design.has_value()) << order << " at " << corner;
                    const bool high = response == butterworth_response::highpass;
                    own             = std::max(own, cuts_support::from_the_formula(*design, order, high, corner).most);
                }
            }
            std::printf(" %.2g", own);
            most = std::max(most, own);
        });
        return most;
    }

    /// The same of one cut.
    template <typename S, std::size_t Order>
    double one_from_the_formula(double corner, butterworth_response response) {
        const auto design = butterworth_design<S, Order>::from_spec({corner, response});
        EXPECT_TRUE(design.has_value());
        return cuts_support::from_the_formula(*design, Order, response == butterworth_response::highpass, corner).most;
    }

    /// The bounds of a cut's magnitude from the formula's: from the format's lowest corner to 1/2 less it, which
    /// float has none of, and from 1e-3 of the rate.
    struct bounds {
        double anywhere;
        double inside;
    };

    template <typename S>
    constexpr bounds k_within = std::is_same<S, float>::value    ? bounds{0.0, 0.02}
                                : std::is_same<S, double>::value ? bounds{1e-6, 2e-10}
                                : std::is_same<S, q15>::value    ? bounds{3e-4, 3e-4}
                                                                 : bounds{0.04, 3e-4};

    // The words of a cut beside the formula, over drawn corners, half of them within an octave of the range's ends,
    // where a format's words round the most. Float's below 1e-3 of the rate are another filter, which is a limit.
    // @relation(CAT-BIQUAD-DESIGN-002, CAT-BIQUAD-DESIGN-016, scope=function)
    TYPED_TEST(butterworth_cuts, ItsWordsAreTheButterworthsWhereverTheFormatMakesIt) {
        using sample = TypeParam;
        if (!std::is_same<sample, float>::value) {
            std::printf("the magnitude's distance from the formula's, orders 1 to 16:");
            const double most = most_from_the_formula<sample>(min_frequency<sample>);
            std::printf("; the most %.3g\n", most);
            EXPECT_LT(most, k_within<sample>.anywhere);
        }
        std::printf("and from 1e-3 of the rate:");
        const double most = most_from_the_formula<sample>(1e-3);
        std::printf("; the most %.3g\n", most);
        EXPECT_LT(most, k_within<sample>.inside);
    }

    // The worst corner the wide run found in each range (`catenae_cut_distance 50000 1` and `50000 2`), all low-passes:
    // each is within its bound, and past the third of it, so that a bound says what a caller meets.
    // @relation(CAT-BIQUAD-DESIGN-016, scope=function)
    TEST(butterworth_cuts, TheWorstCornersFoundAreWithinTheBounds) {
        constexpr butterworth_response low         = butterworth_response::lowpass;
        const double                   single      = one_from_the_formula<float, 16>(0.001047068173558302, low);
        const double                   wide        = one_from_the_formula<double, 16>(1.0093459143255183e-05, low);
        const double                   wide_inside = one_from_the_formula<double, 16>(0.0010017933877655353, low);
        const double                   coarse      = one_from_the_formula<q15, 15>(0.0010090661912307414, low);
        const double                   fine        = one_from_the_formula<q31, 16>(0.00010039719095367648, low);
        std::printf("the worst found: float %.4g, double %.4g and %.4g, q15 %.4g, q31 %.4g\n", single, wide,
                    wide_inside, coarse, fine);
        EXPECT_LT(single, k_within<float>.inside);
        EXPECT_LT(wide, k_within<double>.anywhere);
        EXPECT_LT(wide_inside, k_within<double>.inside);
        EXPECT_LT(coarse, k_within<q15>.anywhere);
        EXPECT_LT(fine, k_within<q31>.anywhere);
        // Double's words move with the last bit of a target's tangent, and the others' do not.
        EXPECT_GT(single, k_within<float>.inside / 3.0);
        EXPECT_GT(coarse, k_within<q15>.anywhere / 3.0);
        EXPECT_GT(fine, k_within<q31>.anywhere / 3.0);
    }

    // In q31 and Q4.27 the design a cut's words make beside the double one, over its passband: at the two ends of the
    // range every order, and just inside them the worst corner found (`catenae_cut_distance`).
    // @relation(CAT-BIQUAD-DESIGN-006, scope=function)
    TYPED_TEST(butterworth_cuts, AFixedCutIsTheDoubleOneWithinTheCardsBound) {
        using sample = TypeParam;
        if constexpr (std::is_same<sample, q31>::value || std::is_same<sample, q4_27>::value) {
            double most = 0.0;
            std::printf("dB from the double design at 1e-4 and 0.4999, orders 1 to 16:");
            each_order<16>([&most](auto n) {
                constexpr std::size_t order = decltype(n)::value;
                double                own   = 0.0;
                for (const double corner : {1e-4, 0.4999}) {
                    for (const butterworth_response response : k_responses) {
                        const auto fixed = butterworth_design<sample, order>::from_spec({corner, response});
                        const auto exact = butterworth_design<double, order>::from_spec({corner, response});
                        ASSERT_TRUE(fixed.has_value() && exact.has_value());
                        const bool high = response == butterworth_response::highpass;
                        own = std::max(own, cuts_support::decibels_between(*fixed, *exact, high, corner, 128).most);
                    }
                }
                std::printf(" %.4f", own);
                most = std::max(most, own);
            });
            std::printf("\n");
            EXPECT_LT(most, 0.062);
#if !defined(CATENAE_TEST_EMULATED) // to its last digit, which another target's tangent can move
            EXPECT_NEAR(most, 0.0615, 0.00005);
#endif
            const double corner = 0.00010039719095367648;
            const auto   fixed  = butterworth_design<sample, 16>::from_spec({corner, butterworth_response::lowpass});
            const auto   exact  = butterworth_design<double, 16>::from_spec({corner, butterworth_response::lowpass});
            ASSERT_TRUE(fixed.has_value() && exact.has_value());
            const double inside = cuts_support::decibels_between(*fixed, *exact, false, corner, 1024).most;
            std::printf("and the worst corner found, a low-pass of order 16 at %.17g: %.4f dB\n", corner, inside);
            EXPECT_LT(inside, 0.35);
            EXPECT_GT(inside, 0.15);
        }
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

    /// The rows of an order's cut made in double are given back in a format, and the design compared with the one
    /// its designer makes there. Order is the type's.
    template <typename S, std::size_t Order>
    void expect_its_rows_give_it_back(const butterworth_spec& spec, int& made, int& gone) {
        const auto wanted = butterworth_design<S, Order>::from_spec(spec);
        const auto exact  = butterworth_design<double, Order>::from_spec(spec);
        ASSERT_TRUE(exact.has_value());
        if (!wanted) {
            ++gone;
            return;
        }
        const auto back = biquad_design<S, Order / 2>::from_rows(
            {exact->table(), spec.response == butterworth_response::highpass ? 0.5 : 0.0,
             catenae::latency_band::passband});
        ASSERT_TRUE(back.has_value()) << spec.order << " at " << spec.cutoff;
        ++made;
        EXPECT_EQ(back->table(), wanted->table());
        EXPECT_EQ(back->gain_shift(), wanted->gain_shift());
        rows_support::expect_same_numbers(*back, *wanted);
    }

    // The rows of a design made in double, given back, are the design: an odd order's first row, and the rows at
    // the end that pass their input, among them. Of eight sections, an order whose last passes its input, the
    // odd order that runs all eight and the highest.
    // @relation(CAT-BIQUAD-DESIGN-018, CAT-BIQUAD-ROWS-008, scope=function)
    TYPED_TEST(butterworth_cuts, ACutsRowsGiveItsDesignBack) {
        int made = 0;
        int gone = 0;
        for (const butterworth_response response : k_responses) {
            for (const double corner : cuts_support::corners(min_frequency<TypeParam>, k_corners)) {
                for (std::uint32_t order = 1; order <= 8; ++order) {
                    expect_its_rows_give_it_back<TypeParam, 8>({corner, response, order}, made, gone);
                }
            }
            for (const double corner : {0.01, 0.4}) {
                for (const std::uint32_t order : {13u, 15u, 16u}) {
                    expect_its_rows_give_it_back<TypeParam, 16>({corner, response, order}, made, gone);
                }
            }
        }
        std::printf("%d cuts' rows given back, %d refused by their designer\n", made, gone);
        EXPECT_GT(made, 0);
        EXPECT_EQ(gone, 0);
    }

} // namespace
