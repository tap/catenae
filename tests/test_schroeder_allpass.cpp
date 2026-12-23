/// @file test_schroeder_allpass.cpp
/// @brief The fixed Schroeder section.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>

#include <gtest/gtest.h>

#include "catenae/schroeder_allpass.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"

namespace {

    template <typename S>
    class schroeder_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(schroeder_formats, formats, );

    // @relation(CAT-SCHROEDER-001, scope=function)
    TYPED_TEST(schroeder_formats, StageContract) {
        using section   = catenae::schroeder_allpass<TypeParam, 2, 7>;
        const auto made = section::from_spec({TypeParam{-0.75}});
        ASSERT_TRUE(made.has_value());
        EXPECT_TRUE(catenae_test::reset_ignores_storage(*made));
        EXPECT_TRUE(catenae_test::counts_are_exact(*made));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(*made, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(*made));
    }

    // @relation(CAT-SCHROEDER-001, scope=function)
    TYPED_TEST(schroeder_formats, ZeroGainDelaysBitsEvenWhenSubnormalArithmeticFlushes) {
        using section                       = catenae::schroeder_allpass<TypeParam, 1, 3>;
        constexpr auto                 tiny = std::numeric_limits<TypeParam>::denorm_min();
        const std::array<TypeParam, 6> input{TypeParam{-0.0}, tiny, -tiny, TypeParam{1}, TypeParam{-1}, TypeParam{0}};
        for (const auto gain : {TypeParam{0}, TypeParam{-0.0}}) {
            const auto made = section::from_spec({gain});
            ASSERT_TRUE(made.has_value());
            typename section::state     st{};
            typename section::workspace ws{};
            catenae::stage_traits<section>::reset(*made, st);
            std::array<TypeParam, 9> block{};
            std::memcpy(block.data(), input.data(), input.size() * sizeof(TypeParam));
            ASSERT_EQ(made->run(st, ws, block, block), block.size());
            const std::array<TypeParam, 3> rest{};
            EXPECT_EQ(std::memcmp(block.data(), rest.data(), rest.size() * sizeof(TypeParam)), 0);
            EXPECT_EQ(std::memcmp(block.data() + 3, input.data(), input.size() * sizeof(TypeParam)), 0);
        }
    }

    // @relation(CAT-SCHROEDER-003, scope=function)
    TYPED_TEST(schroeder_formats, LargestDelayAcceptsDefaultWithoutAllocatingTheLine) {
        // Four visits per block at g = 0.5, with 72 blocks to drain the line.
        constexpr std::size_t longest = 0xFFFFFFFFu / 288u;
        using section                 = catenae::schroeder_allpass<TypeParam, 1, longest>;
        const auto made               = section::from_spec({});
        ASSERT_TRUE(made.has_value());
        EXPECT_EQ(made->tail_frames(), longest * 288u);
        EXPECT_EQ(made->practical_tail_frames(), longest * 64u);
        const auto beyond = section::from_spec({TypeParam{0.75}});
        ASSERT_FALSE(beyond.has_value());
        EXPECT_EQ(beyond.error(), catenae::status::out_of_range);
    }

    // @relation(CAT-SCHROEDER-002, scope=function)
    TEST(schroeder_allpass, AtAuditRunChecksTheFlushToZeroSetting) {
        using section   = catenae::schroeder_allpass<float, 1, 3>;
        const auto made = section::from_spec({});
        ASSERT_TRUE(made.has_value());
        section::state       st{};
        section::workspace   ws{};
        std::array<float, 8> buffer{};
        const auto           run = [&] { static_cast<void>(made->run(st, ws, buffer, buffer)); };
        run();
        if constexpr (catenae::detail::k_subnormal_control<float>) {
            const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
            if constexpr (catenae::detail::k_audit_level) {
                CATENAE_EXPECT_CHECK(catenae::check::flush_to_zero, run());
            }
            else {
                run();
            }
        }
        EXPECT_TRUE(catenae::detail::flush_to_zero_as_stated<float>());
    }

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
        EXPECT_FLOAT_EQ(spec.gain, 0.5F);
        EXPECT_FLOAT_EQ(changed.gain, -0.75F);
        EXPECT_TRUE(section::from_spec(changed).has_value());
        EXPECT_FALSE(section::from_spec({1.0F}).has_value());
        EXPECT_FALSE(section::from_spec({-1.0F}).has_value());
        for (const auto gain : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                                -std::numeric_limits<float>::infinity()}) {
            const auto rejected = section::from_spec({gain});
            ASSERT_FALSE(rejected.has_value());
            EXPECT_EQ(rejected.error(), catenae::status::invalid_argument);
        }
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

    // @relation(CAT-CHAIN-032, CAT-CHAIN-006, CAT-CHAIN-009, scope=function)
    TEST(schroeder_allpass, ComposedTailMustFitTheFlushCounter) {
        using section   = catenae::schroeder_allpass<double, 1, 32>;
        const auto made = section::from_spec({0.999998});
        ASSERT_TRUE(made.has_value());
        const auto            pair = *made | *made;
        decltype(pair)::state st{};
        pair.reset(st);
        EXPECT_GT(made->tail_frames(), 0xFFFFFFFFu / 2u);
        EXPECT_EQ(pair.flush_remaining(st), 2u * made->practical_tail_frames());
        CATENAE_EXPECT_CHECK(catenae::check::argument_out_of_range, static_cast<void>(pair.tail_frames()));
        CATENAE_EXPECT_CHECK(catenae::check::argument_out_of_range,
                             static_cast<void>(pair.flush_remaining(st, catenae::tail::exact)));
    }

    // @relation(CAT-SCHROEDER-006, scope=function)
    TEST(schroeder_allpass, RoundingAtTheFloatPoleLimit) {
        using section   = catenae::schroeder_allpass<float, 1, 1>;
        const auto made = section::from_spec({-1.0F + 64.0F * std::numeric_limits<float>::epsilon()});
        ASSERT_TRUE(made.has_value());
        section::state     st{};
        section::workspace ws{};
        catenae::stage_traits<section>::reset(*made, st);
        // The final recurrence step at a DC plateau, without a multi-million-frame warmup.
        // A cell just below 2 can round back to itself under a constant unit input.
        st.line[0] = 1.9882738590240478515625F;
        std::array<float, 1> sample{1.0F};
        EXPECT_EQ(made->run(st, ws, sample, sample), 1u);
        EXPECT_LT(sample[0], 0.995F);
        EXPECT_GT(sample[0], 0.98F);
        EXPECT_NEAR(st.line[0], 1.9882738590240478515625F, 2.0F * std::numeric_limits<float>::epsilon());
    }

} // namespace
