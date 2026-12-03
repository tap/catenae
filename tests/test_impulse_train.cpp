/// @file test_impulse_train.cpp
/// @brief impulse_train's contract (include/catenae/impulse_train.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <array>
#include <cstddef>
#include <type_traits>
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

    // Verifies CAT-IMPULSE-003.
    TYPED_TEST(impulse_train, ADesignSetBetweenCallsTakesEffectAtTheNextImpulse) {
        using sample   = TypeParam;
        using train_t  = catenae::basic_impulse_train<sample, 1>;
        using design_t = catenae::impulse_train_design<sample>;
        static_assert(std::is_same<typename train_t::design_type, design_t>::value, "the design it names");
        // A default design is the constructor's: one impulse of 1.
        EXPECT_EQ(generator_test::run(train_t{design_t{}}, 16), generator_test::run(train_t{}, 16));
        EXPECT_EQ(generator_test::run(train_t{design_t{}.with_period(5).with_amplitude(sample{0.5})}, 32),
                  generator_test::run(train_t{5, sample{0.5}}, 32));
        train_t train{4, sample{1}};
        EXPECT_EQ(train.design().period, 4u);
        EXPECT_EQ(train.design().amplitude, sample{1});
        typename train_t::state st{};
        std::array<sample, 6>   first{};
        std::array<sample, 12>  rest{};
        train.generate(st, catenae::span<sample>(first)); // impulses at frames 0 and 4; the next is due at 8
        train.set_design(train.design().with_period(6).with_amplitude(sample{0.5}));
        EXPECT_EQ(train.period(), 6u);
        EXPECT_EQ(train.amplitude(), sample{0.5});
        train.generate(st, catenae::span<sample>(rest)); // frames 6 to 17
        for (std::size_t n = 0; n < first.size(); ++n) {
            EXPECT_EQ(first[n], n % 4 == 0 ? sample{1} : sample{0}) << n;
        }
        for (std::size_t n = 0; n < rest.size(); ++n) {
            const std::size_t frame = first.size() + n;
            EXPECT_EQ(rest[n], frame == 8 || frame == 14 ? sample{0.5} : sample{0}) << frame;
        }
    }

} // namespace
