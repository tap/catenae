/// @file test_schroeder_allpass.cpp
/// @brief The fixed Schroeder section.
//
// Copyright 2026 Timothy Place

#include <array>
#include <limits>

#include <gtest/gtest.h>

#include "catenae/schroeder_allpass.h"

namespace {

    // @relation(CAT-SCHROEDER-001, scope=function)
    TEST(schroeder_allpass, ImpulseAndReset) {
        using section = catenae::schroeder_allpass<float, 2, 2>;
        static_assert(catenae::stage_traits<section>::opted_in);
        static_assert(!catenae::stage_traits<section>::has_exact_latency);
        const auto made = section::from_spec({});
        ASSERT_TRUE(made.has_value());
        section::state              st{};
        section::workspace          ws{};
        const std::array<float, 12> input{1.0F};
        const std::array<float, 12> expected{0.5F, 0, 0, 0, 0.75F, 0, 0, 0, -0.375F, 0, 0, 0};
        auto                        data = input;
        catenae::stage_traits<section>::reset(*made, st);
        EXPECT_EQ(made->run(st, ws, data, data), 6u);
        EXPECT_EQ(data, expected);
        catenae::stage_traits<section>::reset(*made, st);
        EXPECT_EQ(made->run(st, ws, {}, {}), 0u);
        for (std::size_t i = 0; i < input.size(); i += 2) {
            EXPECT_EQ(made->run(st, ws, {input.data() + i, 2}, {data.data() + i, 2}), 1u);
        }
        EXPECT_EQ(data, expected);
    }

    // @relation(CAT-SCHROEDER-002, scope=function)
    TEST(schroeder_allpass, DelayAndDrain) {
        using section   = catenae::schroeder_allpass<double, 1, 3>;
        const auto pure = section::from_spec({0.0});
        ASSERT_TRUE(pure.has_value());
        EXPECT_EQ(pure->tail_frames(), 3u);
        EXPECT_FLOAT_EQ(pure->latency().nominal, 3.0F);
        EXPECT_FLOAT_EQ(pure->latency().deviation, 0.0F);
        const auto made = section::from_spec({-0.5});
        ASSERT_TRUE(made.has_value());
        EXPECT_FLOAT_EQ(made->latency().nominal, 9.0F);
        EXPECT_GE(made->latency().deviation, 8.0F);
        section::state     st{};
        section::workspace ws{};
        catenae::stage_traits<section>::reset(*made, st);
        std::array<double, 1> sample{1.0};
        EXPECT_EQ(made->run(st, ws, sample, sample), 1u);
        for (std::size_t i = 0; i < made->tail_frames() + 3; ++i) {
            sample[0] = 0.0;
            ASSERT_EQ(made->run(st, ws, sample, sample), 1u);
            if (i >= made->practical_tail_frames()) {
                EXPECT_LE(std::abs(sample[0]), 1.0e-6);
            }
            if (i >= made->tail_frames()) {
                EXPECT_DOUBLE_EQ(sample[0], 0.0);
            }
        }
    }

    // @relation(CAT-SCHROEDER-003, scope=function)
    TEST(schroeder_allpass, SpecAndBounds) {
        using section = catenae::schroeder_allpass<float, 1, 16>;
        constexpr catenae::schroeder_allpass_spec<float> spec{};
        constexpr auto                                   changed = spec.with_gain(-0.75F);
        static_assert(spec.gain == 0.5F && changed.gain == -0.75F);
        EXPECT_TRUE(section::from_spec(changed).has_value());
        EXPECT_FALSE(section::from_spec({1.0F}).has_value());
        EXPECT_FALSE(section::from_spec({-1.0F}).has_value());
        EXPECT_FALSE(section::from_spec({std::numeric_limits<float>::quiet_NaN()}).has_value());
        using wide = catenae::schroeder_allpass<double, 1, 112>;
        EXPECT_FALSE(wide::from_spec({0.9999999}).has_value());
    }

    // @relation(CAT-SCHROEDER-004, scope=function)
    TEST(schroeder_allpass, OutputCanExceedUnity) {
        using section   = catenae::schroeder_allpass<float, 1, 1>;
        const auto made = section::from_spec({0.5F});
        ASSERT_TRUE(made.has_value());
        section::state     st{};
        section::workspace ws{};
        catenae::stage_traits<section>::reset(*made, st);
        std::array<float, 2> samples{1.0F, 1.0F};
        EXPECT_EQ(made->run(st, ws, samples, samples), 2u);
        EXPECT_FLOAT_EQ(samples[1], 1.25F);
    }

    // @relation(CAT-SCHROEDER-001, scope=function)
    TEST(schroeder_allpass, ReplacementStartsAtRest) {
        using section     = catenae::schroeder_allpass<double, 1, 4>;
        const auto before = section::from_spec({-0.75});
        const auto after  = section::from_spec({0.75});
        ASSERT_TRUE(before.has_value());
        ASSERT_TRUE(after.has_value());
        section::state        used{}, fresh{};
        section::workspace    ws{};
        std::array<double, 9> a{1.0}, b{1.0};
        EXPECT_EQ(before->run(used, ws, a, a), a.size());
        catenae::stage_traits<section>::reset(*after, used);
        a = b;
        EXPECT_EQ(after->run(used, ws, a, a), a.size());
        EXPECT_EQ(after->run(fresh, ws, b, b), b.size());
        EXPECT_EQ(a, b);
    }

    // @relation(CAT-SCHROEDER-003, scope=function)
    TEST(schroeder_allpass, AdjacentGains) {
        using small  = catenae::schroeder_allpass<float, 1, 1>;
        const auto g = 1.0F - 64.0F * std::numeric_limits<float>::epsilon();
        EXPECT_TRUE(small::from_spec({g}).has_value());
        EXPECT_FALSE(small::from_spec({std::nextafter(g, 1.0F)}).has_value());
        using large           = catenae::schroeder_allpass<double, 1, 112>;
        constexpr auto blocks = 0xFFFFFFFFu / 72u / 112u;
        const double   limit  = 1. - 2. / blocks;
        EXPECT_TRUE(large::from_spec({std::nextafter(limit, 0.)}).has_value());
        EXPECT_FALSE(large::from_spec({std::nextafter(limit, 1.)}).has_value());
    }

} // namespace
