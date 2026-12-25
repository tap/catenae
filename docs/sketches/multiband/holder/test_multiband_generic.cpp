// Copyright 2026 Timothy Place

/// @file test_multiband_generic.cpp
/// @brief The library's generic harness over whole multibands, either form of the crossover.
///
/// Throwaway (docs/sketches/multiband).

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae_test/harness.h"
#include "multiband_class.h"
#include "multiband_support.h"

namespace {

    using catenae::delay;
    using catenae::operator|;
    using holder_test::crossed;
    using holder_test::level;
    using sketch::crossover;
    using sketch::multiband_of;
    using sketch::redesign;

    template <typename Chain>
    void generic(const Chain& chain) {
        EXPECT_TRUE(catenae_test::reset_ignores_storage(chain));
        EXPECT_TRUE(catenae_test::counts_are_exact(chain));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(chain, false));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(chain));
    }

    template <typename S, std::size_t Ch, std::size_t I>
    auto band() {
        if constexpr (I % 3 == 0) {
            return level<S, Ch>(0.5);
        }
        else if constexpr (I % 3 == 1) {
            return delay<S, Ch, 5 + I>{};
        }
        else {
            return level<S, Ch>(-0.75) | delay<S, Ch, 30>{};
        }
    }

    template <typename S, std::size_t Ch, redesign Form, std::size_t... I>
    void of(std::index_sequence<I...>) {
        SCOPED_TRACE(::testing::Message() << sizeof...(I) << " bands of " << Ch);
        generic(multiband_of(crossed<crossover<S, Ch, sizeof...(I), 4, Form>>(), band<S, Ch, I>()...));
    }

    template <typename S>
    class multiband_generic : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(multiband_generic, formats, );

    TYPED_TEST(multiband_generic, From2To8Bands) {
        of<TypeParam, 1, redesign::steps>(std::make_index_sequence<2>{});
        of<TypeParam, 2, redesign::ramps>(std::make_index_sequence<2>{});
        of<TypeParam, 2, redesign::steps>(std::make_index_sequence<3>{});
        of<TypeParam, 1, redesign::ramps>(std::make_index_sequence<3>{});
        of<TypeParam, 1, redesign::steps>(std::make_index_sequence<4>{});
        of<TypeParam, 2, redesign::ramps>(std::make_index_sequence<4>{});
        of<TypeParam, 2, redesign::steps>(std::make_index_sequence<5>{});
        of<TypeParam, 1, redesign::ramps>(std::make_index_sequence<6>{});
        of<TypeParam, 1, redesign::steps>(std::make_index_sequence<8>{});
        of<TypeParam, 2, redesign::ramps>(std::make_index_sequence<8>{});
    }

    TEST(multiband_generic, TheClassSpelling) {
        generic(holder_test::multiband_class{crossed<crossover<float, 2, 3>>(), level<float, 2>(0.5),
                                             delay<float, 2, 9>{}, level<float, 2>(2.0)});
    }

} // namespace
