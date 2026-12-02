/// @file test_impulse_train.cpp
/// @brief impulse_train's contract (include/catenae/impulse_train.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <cstddef>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/impulse_train.h"
#include "generator_support.h"

namespace {

    template <typename S>
    class impulse_train : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(impulse_train, formats, );

    // Verifies CAT-IMPULSE-001.
    TYPED_TEST(impulse_train, AnImpulseEveryPeriodAndSilenceBetween) {
        using sample = TypeParam;
        const catenae::basic_impulse_train<sample, 2> train{48, sample{0.5}};
        const std::vector<sample>                     out = generator_test::run(train, 500);
        for (std::size_t n = 0; n < 500; ++n) {
            const sample expected = n % 48 == 0 ? sample{0.5} : sample{0};
            ASSERT_EQ(out[2 * n], expected) << n;
            ASSERT_EQ(out[2 * n + 1], expected) << n;
        }
        EXPECT_EQ(generator_test::run(train, 500, {1, 47, 0, 49, 3}), out);
        // A period of 1 is the amplitude at every frame.
        for (const sample v : generator_test::run(catenae::basic_impulse_train<sample, 1>{1, sample{0.25}}, 64)) {
            ASSERT_EQ(v, sample{0.25});
        }
    }

    // Verifies CAT-IMPULSE-002.
    TYPED_TEST(impulse_train, APeriodOfZeroIsOneImpulse) {
        using sample = TypeParam;
        const catenae::basic_impulse_train<sample, 1> click{};
        EXPECT_EQ(click.period(), 0u);
        const std::vector<sample> out = generator_test::run(click, 100000, {1, 4096});
        EXPECT_EQ(out[0], sample{1});
        for (std::size_t n = 1; n < out.size(); ++n) {
            ASSERT_EQ(out[n], sample{0}) << n;
        }
    }

} // namespace
