/// @file test_generator_traits.cpp
/// @brief generator_traits' contract (include/catenae/generator_traits.h), on a toy ramp and on
/// the library's generators.
//
// Copyright 2026 Timothy Place

#include <cstdint>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/generator_traits.h"
#include "catenae/impulse_train.h"
#include "catenae/noise.h"
#include "catenae/pink_noise.h"
#include "catenae/tone.h"
#include "generator_support.h"

namespace {

    using ramp   = generator_test::ramp<float, 2>;
    using traits = catenae::generator_traits<ramp>;

    // @relation(CAT-GENERATOR-001, scope=function)
    TEST(generator_traits, ReadsTheDeclaredMembers) {
        static_assert(std::is_same<traits::output_port, catenae::port<float, 2>>::value, "what it writes");
        static_assert(traits::opted_in, "the toy opts in");
        static_assert(catenae::generator_traits<catenae::tone<float, 2>>::opted_in, "a tone is a generator");
        static_assert(catenae::generator_traits<catenae::noise<double, 1>>::opted_in, "a noise is");
        static_assert(catenae::generator_traits<catenae::pink_noise<float, 6>>::opted_in, "a pink noise is");
        static_assert(catenae::generator_traits<catenae::impulse_train<float, 1>>::opted_in, "an impulse train is");
        SUCCEED();
    }

    // @relation(CAT-GENERATOR-002, scope=function)
    TEST(generator_traits, ItsStateIsPlainStorageWithOneWayToRest) {
        static_assert(!traits::rests_at_zero && catenae::detail::k_is_plain_storage<traits::state>, "resets");
        static_assert(catenae::generator_traits<catenae::impulse_train<float, 2>>::rests_at_zero, "rests at zero");
        static_assert(!catenae::generator_traits<catenae::noise<float, 2>>::rests_at_zero, "seeded, so it resets");
        static_assert(catenae::detail::k_is_plain_storage<catenae::pink_noise<float, 2>::state>, "plain storage");
        static_assert(std::is_trivially_copyable<catenae::pink_noise<float, 2>>::value
                          && sizeof(catenae::pink_noise<float, 2>) <= 512,
                      "a configuration is small and trivially copyable (D54)");
        SUCCEED();
    }

    // @relation(CAT-GENERATOR-003, scope=function)
    TEST(generator_traits, WritesExactlyTheFramesAskedForInAnyChunking) {
        const ramp               r{10.0f, 0.5f};
        const std::vector<float> whole = generator_test::run(r, 257);
        ASSERT_EQ(whole.size(), 2u * 257u);
        for (std::size_t n = 0; n < 257; ++n) {
            EXPECT_EQ(whole[2 * n], 10.0f + 0.5f * static_cast<float>(n));
            EXPECT_EQ(whole[2 * n + 1], 11.0f + 0.5f * static_cast<float>(n));
        }
        // Calls of any size, an empty one among them, write the same frames.
        EXPECT_EQ(generator_test::run(r, 257, {1, 0, 7, 64, 3}), whole);
        EXPECT_EQ(generator_test::run(catenae::tone<float, 2>{0.013, 0.5f}, 300, {5, 0, 1, 128}),
                  generator_test::run(catenae::tone<float, 2>{0.013, 0.5f}, 300));
    }

} // namespace
