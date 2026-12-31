/// @file crossover_orders_shapes.h
/// @brief What the crossover's battery at the orders other than 4 and 8 runs over: a shape of four bands
/// of each order in `float` and `double`, fewer on a board, for its two sources.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_CROSSOVER_ORDERS_SHAPES_H
#define CATENAE_TESTS_CROSSOVER_ORDERS_SHAPES_H

#include <cstddef>
#include <type_traits>

#include <gtest/gtest.h>

#include "crossover_support.h"

namespace crossover_orders_shapes {

    template <typename S, std::size_t Order>
    using four_bands = crossover_support::shape<S, 1, 4, Order>;

#if defined(CATENAE_TEST_EMULATED)
    // One of each kind: no pair, a pair and a pole, no pole but Q 1/2, both, three pairs with a pole and
    // the widest, and in double the two kinds whose words are most unlike.
    using shapes = ::testing::Types<four_bands<float, 1>, four_bands<float, 2>, four_bands<float, 3>,
                                    four_bands<float, 6>, four_bands<float, 16>, four_bands<double, 5>>;
#else
    using shapes =
        ::testing::Types<four_bands<float, 1>, four_bands<float, 2>, four_bands<float, 3>, four_bands<float, 5>,
                         four_bands<float, 6>, four_bands<float, 7>, four_bands<float, 9>, four_bands<float, 10>,
                         four_bands<float, 11>, four_bands<float, 12>, four_bands<float, 13>, four_bands<float, 14>,
                         four_bands<float, 15>, four_bands<float, 16>, four_bands<double, 1>, four_bands<double, 2>,
                         four_bands<double, 3>, four_bands<double, 5>, four_bands<double, 6>, four_bands<double, 7>,
                         four_bands<double, 9>, four_bands<double, 10>, four_bands<double, 11>, four_bands<double, 12>,
                         four_bands<double, 13>, four_bands<double, 14>, four_bands<double, 15>,
                         four_bands<double, 16>>;
#endif

    /// A count as printf takes it on every target.
    inline unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    /// `f` of each order of `Orders`, as a constant.
    template <std::size_t... Orders, typename F>
    void every_order(F f) {
        (f(std::integral_constant<std::size_t, Orders>{}), ...);
    }

} // namespace crossover_orders_shapes

#endif // CATENAE_TESTS_CROSSOVER_ORDERS_SHAPES_H
