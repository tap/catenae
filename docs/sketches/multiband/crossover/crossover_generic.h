// Copyright 2026 Timothy Place

/// @file crossover_generic.h
/// @brief The generic harness over one order of crossover: both forms, 2 to 10 bands, 1 and 2
/// channels, in float and in double. A source defines SKETCH_GENERIC_ORDER, SKETCH_GENERIC_SUITE and
/// SKETCH_GENERIC_BOTH and includes this, so that each order is a translation unit of its own and the orders compile
/// side by side.
///
/// Throwaway (docs/sketches/multiband).

#ifndef SKETCH_CROSSOVER_GENERIC_H
#define SKETCH_CROSSOVER_GENERIC_H

#include <cstddef>

#include <gtest/gtest.h>

#include "catenae_test/harness.h"
#include "crossover_support.h"
#include "sketch/crossover.h"

namespace crossover_generic {

    /// The four generic tests on a default crossover of this type: reset from any storage, exact
    /// counts, the arrival numbers of a stage whose latency is not exact, and any split bit for bit.
    template <typename Stage>
    void generic(const char* form, std::size_t ch, std::size_t bands, std::size_t order) {
        SCOPED_TRACE(::testing::Message() << form << ", " << ch << " ch, " << bands << " bands, order " << order);
        const auto made = crossover_test::one_of<Stage>(typename Stage::spec_type{});
        ASSERT_TRUE(made.has_value());
        const Stage stage = *made;
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, false));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage));
    }

    /// Both forms at `Bands`, one at one channel and the other at two, which form at which turning
    /// with the count of bands; `Both` runs each form at both.
    template <typename S, std::size_t Bands, std::size_t Order, bool Both>
    void at_bands() {
        using sketch::crossover;
        using sketch::redesign;
        constexpr std::size_t a = 1 + Bands % 2;
        constexpr std::size_t b = 3 - a;
        generic<crossover<S, a, Bands, Order, redesign::steps>>("steps", a, Bands, Order);
        generic<crossover<S, b, Bands, Order, redesign::ramps>>("ramps", b, Bands, Order);
        if constexpr (Both) {
            generic<crossover<S, b, Bands, Order, redesign::steps>>("steps", b, Bands, Order);
            generic<crossover<S, a, Bands, Order, redesign::ramps>>("ramps", a, Bands, Order);
        }
    }

    /// 2 to 10 bands.
    template <typename S, std::size_t Order, bool Both>
    void over_bands() {
        at_bands<S, 2, Order, Both>();
        at_bands<S, 3, Order, Both>();
        at_bands<S, 4, Order, Both>();
        at_bands<S, 5, Order, Both>();
        at_bands<S, 6, Order, Both>();
        at_bands<S, 7, Order, Both>();
        at_bands<S, 8, Order, Both>();
        at_bands<S, 9, Order, Both>();
        at_bands<S, 10, Order, Both>();
    }

} // namespace crossover_generic

#if defined(SKETCH_GENERIC_ORDER)

// A suite of its own for each order: GoogleTest holds one fixture class to a suite's name, and each
// translation unit's is its own. The two macros expand their arguments before GoogleTest pastes them.
#define SKETCH_GENERIC_FIXTURE(suite)                                                                                  \
    template <typename S>                                                                                              \
    class suite : public ::testing::Test {}
#define SKETCH_GENERIC_SUITE_OF(suite, types) TYPED_TEST_SUITE(suite, types, )
#define SKETCH_GENERIC_TEST(suite, name) TYPED_TEST(suite, name)

namespace {

    using formats = ::testing::Types<float, double>;
    SKETCH_GENERIC_FIXTURE(SKETCH_GENERIC_SUITE);
    SKETCH_GENERIC_SUITE_OF(SKETCH_GENERIC_SUITE, formats);

    SKETCH_GENERIC_TEST(SKETCH_GENERIC_SUITE, From2To10Bands) {
        crossover_generic::over_bands<TypeParam, SKETCH_GENERIC_ORDER, SKETCH_GENERIC_BOTH>();
    }

} // namespace

#endif

#endif // SKETCH_CROSSOVER_GENERIC_H
