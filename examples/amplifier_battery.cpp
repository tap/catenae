/// @file amplifier_battery.cpp
/// @brief The battery of the stage written in amplifier.h (guide: Writing a controlled stage),
/// run with the library's own on every leg.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <tuple>

#include <gtest/gtest.h>

#include "amplifier.h"
#include "catenae/gain.h"
#include "catenae_test/harness.h"

namespace {

    // ANCHOR: signals
    // A control that moves every frame inside [0, 1], no two neighbouring frames alike.
    float moving(std::size_t i) {
        return 0.5f + 0.45f * std::sin(0.37f * static_cast<float>(i)) + 0.001f * static_cast<float>(i % 7);
    }

    // A control that leaves the range both ways, and is not a number at some frames.
    float wild(std::size_t i) {
        switch (i % 5) {
        case 0:
            return -3.0f;
        case 1:
            return 9.0f;
        case 2:
            return std::numeric_limits<float>::quiet_NaN();
        case 3:
            return std::numeric_limits<float>::infinity();
        default:
            return moving(i);
        }
    }
    // ANCHOR_END: signals

    // ANCHOR: battery
    // @relation(CAT-STAGE-009, CAT-STAGE-010, CAT-STAGE-011, CAT-STAGE-012, CAT-CONTROL-009, scope=function)
    TEST(amplifier, PassesTheGenericTests) {
        constexpr example::amplifier<2> stage{};
        const auto                      sig = catenae_test::signals(moving);
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 1000, sig));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 2000, sig));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64, sig));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 1500, sig));
    }


    // @relation(CAT-STAGE-021, CAT-CONTROL-009, scope=function)
    TEST(amplifier, PassesTheControlChecks) {
        constexpr example::amplifier<2> stage{};
        // A control that does not move is the library's gain at that level, bit for bit.
        EXPECT_TRUE(catenae_test::steady_control_is_its_design(
            stage, catenae_test::signals([](std::size_t) { return 0.25f; }), catenae::gain<float, 2>{0.25f, 0}, 0.0));
        // Held, it is run with its control at rest, 1, or repeating the last frame's value.
        EXPECT_TRUE(catenae_test::held_is_run_repeating(stage, catenae_test::signals(moving),
                                                        catenae_test::signals([](std::size_t) { return 1.0f; })));
        // Out of its range or not a number, it is run with the control clamped.
        EXPECT_TRUE(catenae_test::wild_control_is_clamped(stage, catenae_test::signals(wild),
                                                          std::make_tuple(&example::amplifier<2>::clamp)));
    }
    // ANCHOR_END: battery

    // ANCHOR: card_tests
    // The card's arithmetic: every channel of frame n times the control at frame n.
    TEST(amplifier, IsItsInputTimesTheControl) {
        constexpr example::amplifier<2>  stage{};
        example::amplifier<2>::state     st{};
        example::amplifier<2>::workspace ws{};
        stage.reset(st);
        const std::array<float, 6> in{1.0f, -1.0f, 0.5f, 0.25f, 2.0f, 4.0f};
        const std::array<float, 3> level{0.5f, 1.0f, 0.25f};
        std::array<float, 6>       out{};
        EXPECT_EQ(stage.run(st, ws, in, out, level), 3u);
        const std::array<float, 6> expect{0.5f, -0.5f, 0.5f, 0.25f, 0.5f, 1.0f};
        EXPECT_EQ(std::memcmp(out.data(), expect.data(), sizeof out), 0);
    }


    // The card's Controls: above 1 is 1, below 0 is 0, not a number is 0; it never amplifies.
    TEST(amplifier, NeverAmplifies) {
        constexpr example::amplifier<1>  stage{};
        example::amplifier<1>::state     st{};
        example::amplifier<1>::workspace ws{};
        stage.reset(st);
        const std::array<float, 4> in{1.0f, 1.0f, 1.0f, 1.0f};
        const std::array<float, 4> level{9.0f, -3.0f, std::numeric_limits<float>::quiet_NaN(),
                                         std::numeric_limits<float>::infinity()};
        std::array<float, 4>       out{};
        stage.run(st, ws, in, out, level);
        const std::array<float, 4> expect{1.0f, 0.0f, 0.0f, 1.0f};
        EXPECT_EQ(std::memcmp(out.data(), expect.data(), sizeof out), 0);
    }


    // The card's State: at rest the held form passes the input; after frames with a control, it
    // carries on at the last one's level.
    TEST(amplifier, RestsAtOneAndHoldsTheLastLevel) {
        constexpr example::amplifier<1>  stage{};
        example::amplifier<1>::state     st{};
        example::amplifier<1>::workspace ws{};
        stage.reset(st);
        const std::array<float, 2> in{0.75f, 0.75f};
        std::array<float, 2>       out{};
        stage.run_held(st, ws, in, out);
        EXPECT_EQ(out[0], 0.75f);
        const std::array<float, 2> level{0.5f, 0.25f};
        stage.run(st, ws, in, out, level);
        stage.run_held(st, ws, in, out);
        EXPECT_EQ(out[0], 0.75f * 0.25f);
        EXPECT_EQ(out[1], 0.75f * 0.25f);
    }


    // The card's Limits: a step in the control is a step in the output, in the frame it falls in.
    TEST(amplifier, AStepInTheControlIsAStepInTheOutput) {
        constexpr example::amplifier<1>  stage{};
        example::amplifier<1>::state     st{};
        example::amplifier<1>::workspace ws{};
        stage.reset(st);
        const std::array<float, 4> in{0.5f, 0.5f, 0.5f, 0.5f};
        const std::array<float, 4> level{0.0f, 0.0f, 1.0f, 1.0f};
        std::array<float, 4>       out{};
        stage.run(st, ws, in, out, level);
        const std::array<float, 4> expect{0.0f, 0.0f, 0.5f, 0.5f};
        EXPECT_EQ(std::memcmp(out.data(), expect.data(), sizeof out), 0);
    }


    // The card's Limits: a NaN or an infinity spoils its own frame, even at a level of 0, whose
    // product with an infinity is not a number; the next frame is finite again.
    TEST(amplifier, NonFiniteInputSpoilsOneFrame) {
        constexpr example::amplifier<1>  stage{};
        example::amplifier<1>::state     st{};
        example::amplifier<1>::workspace ws{};
        stage.reset(st);
        const std::array<float, 4> in{0.5f, std::numeric_limits<float>::infinity(),
                                      std::numeric_limits<float>::quiet_NaN(), 0.5f};
        const std::array<float, 4> level{0.0f, 0.0f, 1.0f, 1.0f};
        std::array<float, 4>       out{};
        stage.run(st, ws, in, out, level);
        EXPECT_EQ(out[0], 0.0f);
        EXPECT_TRUE(std::isnan(out[1]));
        EXPECT_TRUE(std::isnan(out[2]));
        EXPECT_EQ(out[3], 0.5f);
    }
    // ANCHOR_END: card_tests

} // namespace
