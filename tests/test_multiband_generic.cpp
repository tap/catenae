/// @file test_multiband_generic.cpp
/// @brief The generic harness over whole multibands: 2 to 8 bands in float, double and Q4.27 behind either
/// form of the crossover, with levels, delays, shapers and the library's own filters in the bands
/// (include/catenae/multiband.h).
//
// Copyright 2026 Timothy Place

#include <cstddef>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/crossover.h"
#include "catenae/delay.h"
#include "catenae/multiband.h"
#include "catenae/resample.h"
#include "catenae/stage.h"
#include "crossover_support.h"
#include "each_band_support.h"
#include "multiband_support.h"

namespace {

    using catenae::crossover;
    using catenae::delay;
    using catenae::multiband_of;
    using catenae::redesign;
    using catenae::operator|;
    using crossover_support::meets_the_contract;
    using each_band_support::crossed;
    using each_band_support::level;
    using multiband_support::shaped;

    /// Band I's stage: a level, a delay, a shaper behind a level, and a level behind a longer delay, in turn.
    template <typename S, std::size_t Ch, std::size_t I>
    auto band() {
        if constexpr (I % 4 == 0) {
            return level<S, Ch>(0.5);
        }
        else if constexpr (I % 4 == 1) {
            return delay<S, Ch, 5 + I>{};
        }
        else if constexpr (I % 4 == 2) {
            return level<S, Ch>(-0.75) | shaped<S, Ch>();
        }
        else {
            return level<S, Ch>(1.5) | delay<S, Ch, 30>{};
        }
    }

    template <typename S, std::size_t Ch, redesign Form, std::size_t... I>
    void of(std::index_sequence<I...>) {
        SCOPED_TRACE(::testing::Message() << crossover_support::name_of<S>() << ", " << crossover_support::name_of(Form)
                                          << ", " << sizeof...(I) << " bands of " << Ch);
        meets_the_contract(multiband_of(crossed<crossover<S, Ch, sizeof...(I), 4, Form>>(), band<S, Ch, I>()...),
                           false);
    }

    template <typename S>
    class multiband_generic : public ::testing::Test {};

    using formats = ::testing::Types<float, double, catenae::q4_27>;
    TYPED_TEST_SUITE(multiband_generic, formats, );

    // @relation(CAT-MULTIBAND-001, scope=function)
    TYPED_TEST(multiband_generic, MeetsTheStageContract) {
        of<TypeParam, 2, redesign::steps>(std::make_index_sequence<3>{});
        of<TypeParam, 1, redesign::ramps>(std::make_index_sequence<4>{});
#if !defined(CATENAE_TEST_EMULATED) // a board's image holds the harness's code for each
        of<TypeParam, 1, redesign::steps>(std::make_index_sequence<2>{});
        of<TypeParam, 2, redesign::ramps>(std::make_index_sequence<2>{});
        of<TypeParam, 1, redesign::ramps>(std::make_index_sequence<3>{});
        of<TypeParam, 2, redesign::steps>(std::make_index_sequence<5>{});
        of<TypeParam, 1, redesign::ramps>(std::make_index_sequence<6>{});
        of<TypeParam, 1, redesign::steps>(std::make_index_sequence<8>{});
        of<TypeParam, 2, redesign::ramps>(std::make_index_sequence<8>{});
#endif
    }

    // With a filter in a band, which the caller aligns, and with bands that double the rate.
    //
    // @relation(CAT-MULTIBAND-001, CAT-MULTIBAND-006, scope=function)
    TEST(multiband_generic_bands, WithAFilterInABandAndWithBandsThatRaiseTheRate) {
        using split     = crossover<float, 2, 2, 8, redesign::steps>;
        const auto x    = crossed<split>(1000.0);
        const auto bell = catenae::biquad<float, 2>::from_spec(catenae::biquad_spec{}.with_frequency(0.01)).value();
        meets_the_contract(multiband_of<catenae::align::by_caller>(x, bell, level<float, 2>(0.5)), false);
        const auto up = catenae::up2<float, 2>{};
        meets_the_contract(multiband_of(x, up, up | delay<float, 2, 3>{}), false);
    }

} // namespace
