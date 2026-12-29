// Copyright 2026 Timothy Place

/// @file test_each_band_generic.cpp
/// @brief The library's generic harness over `each_band` of 2 to 8 bands of unlike stages.
///
/// Throwaway (docs/sketches/multiband).

#include <utility>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"
#include "catenae_fixtures/stages.h"
#include "catenae_test/harness.h"
#include "holder_support.h"

namespace {

    using catenae::delay;
    using catenae::operator|;
    using holder_test::level;
    using holder_test::matrix;
    using sketch::each_band;
    using sketch::each_band_by_caller;

    template <typename Stage>
    void generic(const Stage& stage, bool exact) {
        using traits = catenae::stage_traits<Stage>;
        static_assert(traits::is_frame_synchronous && traits::input_group == 1, "frame by frame");
        static_assert(std::is_trivially_copyable<Stage>::value, "a configuration");
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, exact));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage));
    }

    template <typename S, std::size_t Ch>
    catenae::biquad<S, Ch> low_pass() {
        return catenae::biquad<S, Ch>::from_spec(catenae::biquad_spec{}.with_frequency(0.02)).value();
    }

    /// Band I: a gain, a delay, a filter, a chain of a filter and a delay, a matrix.
    template <typename S, std::size_t Ch, std::size_t I>
    auto band() {
        if constexpr (I % 5 == 0) {
            return level<S, Ch>(0.5);
        }
        else if constexpr (I % 5 == 1) {
            return delay<S, Ch, 3 + I>{};
        }
        else if constexpr (I % 5 == 2) {
            return low_pass<S, Ch>();
        }
        else if constexpr (I % 5 == 3) {
            return low_pass<S, Ch>() | delay<S, Ch, 9>{};
        }
        else {
            return matrix<S, Ch, Ch>();
        }
    }

    /// The same without the filters: every latency exact.
    template <typename S, std::size_t Ch, std::size_t I>
    auto exact_band() {
        if constexpr (I % 3 == 0) {
            return level<S, Ch>(0.5);
        }
        else if constexpr (I % 3 == 1) {
            return delay<S, Ch, 3 + I>{};
        }
        else {
            return matrix<S, Ch, Ch>() | delay<S, Ch, 21>{};
        }
    }

    template <typename S, std::size_t Ch, std::size_t... I>
    void both(std::index_sequence<I...>) {
        SCOPED_TRACE(::testing::Message() << sizeof...(I) << " bands of " << Ch);
        generic(each_band{exact_band<S, Ch, I>()...}, true);
        generic(each_band_by_caller{band<S, Ch, I>()...}, false);
    }

    template <typename S>
    class each_band_generic : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(each_band_generic, formats, );

    TYPED_TEST(each_band_generic, From2To8Bands) {
        both<TypeParam, 1>(std::make_index_sequence<1>{});
        both<TypeParam, 1>(std::make_index_sequence<2>{});
        both<TypeParam, 2>(std::make_index_sequence<3>{});
        both<TypeParam, 1>(std::make_index_sequence<4>{});
        both<TypeParam, 2>(std::make_index_sequence<4>{});
        both<TypeParam, 1>(std::make_index_sequence<5>{});
        both<TypeParam, 2>(std::make_index_sequence<6>{});
        both<TypeParam, 1>(std::make_index_sequence<7>{});
        both<TypeParam, 1>(std::make_index_sequence<8>{});
        both<TypeParam, 2>(std::make_index_sequence<8>{});
    }

    // Bands that change their channel counts, at a ratio, with a backing, a holder in a band, and a
    // bursting stage made steady: what a band may be.
    TEST(each_band_generic, WhatABandMayBe) {
        generic(each_band{matrix<float, 1, 2>(), matrix<float, 2, 1>(), level<float, 1>(0.5)}, true);
        generic(each_band_by_caller{catenae_fixtures::up2_toy<1>{}, catenae_fixtures::up2_toy<2>{}}, true);
        struct near;
        struct far;
        using lag = catenae_fixtures::lagged<float, 2>;
        generic(each_band_by_caller{catenae::name<near>(lag({30, 100})), level<float, 1>(0.5),
                                    catenae::name<far>(lag({5, 400}))},
                false);
        generic(each_band{level<float, 1>(0.5), each_band{delay<float, 1, 7>{}, level<float, 2>(0.5)}}, true);
        const auto even =
            catenae::steady<catenae_fixtures::segmented_stage<1, 32>>{catenae_fixtures::segmented_stage<1, 32>{}};
        generic(each_band{level<float, 1>(0.5), even}, true);
    }

    // In every fixed-point format the stages of a band have.
    TEST(each_band_generic, FixedPoint) {
        generic(each_band{level<catenae::q31, 2>(0.5), delay<catenae::q31, 1, 5>{}, matrix<catenae::q31, 1, 1>()},
                true);
        generic(each_band{level<catenae::q15, 1>(0.5), delay<catenae::q15, 2, 5>{}}, true);
        generic(each_band{level<catenae::q4_27, 1>(0.5), delay<catenae::q4_27, 2, 5>{}}, true);
    }

} // namespace
