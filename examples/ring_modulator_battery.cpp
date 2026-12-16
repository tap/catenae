/// @file ring_modulator_battery.cpp
/// @brief The battery of the stage written in ring_modulator.h (guide: A key), run with the
/// library's own on every leg.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/gain.h"
#include "catenae_test/harness.h"
#include "ring_modulator.h"

namespace {

    // ANCHOR: signals
    // A key that moves every frame, crossing zero, no two neighbouring frames alike.
    float moving(std::size_t i) {
        return 0.9f * std::sin(0.37f * static_cast<float>(i)) + 0.001f * static_cast<float>(i % 7);
    }
    // ANCHOR_END: signals

    // ANCHOR: battery
    // @relation(CAT-STAGE-009, CAT-STAGE-010, CAT-STAGE-011, CAT-STAGE-012, CAT-CONTROL-012, scope=function)
    TEST(ring_modulator, PassesTheGenericTests) {
        constexpr example::ring_modulator<2> stage{};
        const auto                           key = catenae_test::signals(moving);
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 1000, key));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 2000, key));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64, key));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 1500, key));
    }


    // @relation(CAT-STAGE-021, CAT-CONTROL-012, scope=function)
    TEST(ring_modulator, PassesTheKeyChecks) {
        constexpr example::ring_modulator<2> stage{};
        // A key that does not move is the library's gain at that level, bit for bit.
        EXPECT_TRUE(catenae_test::steady_control_is_its_design(
            stage, catenae_test::signals([](std::size_t) { return 0.25f; }), catenae::gain<float, 2>{0.25f, 0}, 0.0));
        // Held, it is run with its key silent, from reset and after any frame.
        EXPECT_TRUE(catenae_test::held_is_run_repeating(stage, catenae_test::signals(moving),
                                                        catenae_test::signals([](std::size_t) { return 0.0f; })));
    }
    // ANCHOR_END: battery

    // ANCHOR: card_tests
    // The card's arithmetic: every channel of frame n times the key at frame n, a mono key.
    TEST(ring_modulator, IsItsInputTimesTheKey) {
        constexpr example::ring_modulator<2>  stage{};
        example::ring_modulator<2>::state     st{};
        example::ring_modulator<2>::workspace ws{};
        const std::array<float, 6>            in{1.0f, -1.0f, 0.5f, 0.25f, 2.0f, 4.0f};
        const std::array<float, 3>            key{0.5f, -1.0f, 0.25f};
        std::array<float, 6>                  out{};
        EXPECT_EQ(stage.run(st, ws, in, out, key), 3u);
        const std::array<float, 6> expect{0.5f, -0.5f, -0.5f, -0.25f, 0.5f, 1.0f};
        EXPECT_EQ(std::memcmp(out.data(), expect.data(), sizeof out), 0);
    }


    // The card's Key: held, the key is silence, and so is what leaves.
    TEST(ring_modulator, HeldIsSilence) {
        constexpr example::ring_modulator<2>  stage{};
        example::ring_modulator<2>::state     st{};
        example::ring_modulator<2>::workspace ws{};
        const std::array<float, 4>            in{0.75f, -0.5f, 1.0f, 0.125f};
        std::array<float, 4>                  out{};
        out.fill(1.0f);
        EXPECT_EQ(stage.run_held(st, ws, in, out), 2u);
        for (const float y : out) {
            EXPECT_EQ(y, 0.0f);
        }
    }


    // The card's description: two tones' product is their sum and their difference, each at half
    // the product of the amplitudes, and neither tone. Two cosines at 0.1 and 0.025 cycles a frame
    // give 0.25 cos(2 pi 0.125 n) + 0.25 cos(2 pi 0.075 n), to float's rounding.
    TEST(ring_modulator, TwoTonesGiveTheirSumAndDifference) {
        constexpr example::ring_modulator<1>  stage{};
        example::ring_modulator<1>::state     st{};
        example::ring_modulator<1>::workspace ws{};
        constexpr double                      two_pi = 6.283185307179586476925;
        std::array<float, 400>                in{};
        std::array<float, 400>                key{};
        std::array<float, 400>                out{};
        for (std::size_t n = 0; n < 400; ++n) {
            in[n]  = static_cast<float>(0.5 * std::cos(two_pi * 0.1 * static_cast<double>(n)));
            key[n] = static_cast<float>(1.0 * std::cos(two_pi * 0.025 * static_cast<double>(n)));
        }
        stage.run(st, ws, in, out, key);
        for (std::size_t n = 0; n < 400; ++n) {
            const double t      = static_cast<double>(n);
            const double expect = 0.25 * std::cos(two_pi * 0.125 * t) + 0.25 * std::cos(two_pi * 0.075 * t);
            EXPECT_NEAR(static_cast<double>(out[n]), expect, 1e-6) << "frame " << n;
        }
    }


    // The card's Limits: a NaN or an infinity in the input or the key spoils its own frame, even
    // where the other is 0, whose product with an infinity is not a number; the next is finite.
    TEST(ring_modulator, NonFiniteInputSpoilsOneFrame) {
        constexpr example::ring_modulator<1>  stage{};
        example::ring_modulator<1>::state     st{};
        example::ring_modulator<1>::workspace ws{};
        const std::array<float, 4>            in{std::numeric_limits<float>::infinity(), 0.0f, 0.5f, 0.5f};
        const std::array<float, 4>            key{0.0f, std::numeric_limits<float>::quiet_NaN(), 1.0f, 0.5f};
        std::array<float, 4>                  out{};
        stage.run(st, ws, in, out, key);
        EXPECT_TRUE(std::isnan(out[0]));
        EXPECT_TRUE(std::isnan(out[1]));
        EXPECT_EQ(out[2], 0.5f);
        EXPECT_EQ(out[3], 0.25f);
    }
    // ANCHOR_END: card_tests

    // ANCHOR: chain_tests
    // The example's chains: the key, delayed by latency_before<T>(), meets the frame of the input it
    // arrived beside. An impulse at frame 100 leaves the low-pass's centre tap at frame 131, and
    // there the key is its frame 100's value.
    // @relation(CAT-CONTROL-013, scope=function)
    TEST(ring_modulator, TheKeyMeetsTheInputItArrivedBeside) {
        EXPECT_EQ(example::modulated.latency_before<example::ring_t>().nominal, static_cast<float>(example::key_delay));
        auto key_memory       = std::make_unique<catenae::memory_of<example::key_path_t>>();
        auto modulated_memory = std::make_unique<catenae::memory_of<example::modulated_t>>();
        example::key_path.reset(key_memory->state);
        example::modulated.reset(modulated_memory->state);
        std::vector<float> in(256 * 2, 0.0f);
        std::vector<float> key_in(256);
        std::vector<float> key(256);
        std::vector<float> out(256 * 2);
        in[100 * 2]     = 1.0f;
        in[100 * 2 + 1] = 1.0f;
        for (std::size_t n = 0; n < 256; ++n) {
            key_in[n] = 0.001f * static_cast<float>(n);
        }
        EXPECT_EQ(example::key_path.process(*key_memory, catenae::span<const float>(key_in), catenae::span<float>(key)),
                  256u);
        EXPECT_EQ(example::modulated.process(*modulated_memory, catenae::span<const float>(in),
                                             catenae::span<float>(out), catenae::key<example::ring_t>(key)),
                  256u);
        const float centre = example::fir_lowpass_taps[31];
        EXPECT_EQ(out[131 * 2], centre * key_in[100]);
        EXPECT_EQ(out[131 * 2 + 1], centre * key_in[100]);
    }


    // A flush runs the ring modulator held behind the low-pass's tail: its key silent, every frame
    // it writes is silence.
    // @relation(CAT-CONTROL-015, scope=function)
    TEST(ring_modulator, AFlushIsSilence) {
        auto memory = std::make_unique<catenae::memory_of<example::modulated_t>>();
        example::modulated.reset(memory->state);
        std::vector<float> in(200 * 2);
        std::vector<float> key(200);
        std::vector<float> out(200 * 2);
        for (std::size_t n = 0; n < 200; ++n) {
            in[2 * n]     = moving(n);
            in[2 * n + 1] = -moving(n);
            key[n]        = moving(n + 50);
        }
        EXPECT_EQ(example::modulated.process(*memory, catenae::span<const float>(in), catenae::span<float>(out),
                                             catenae::key<example::ring_t>(key)),
                  200u);
        std::vector<float> tail(128 * 2, 1.0f);
        const std::size_t  written = example::modulated.flush(*memory, catenae::span<float>(tail));
        EXPECT_GE(written, example::key_delay);
        for (std::size_t i = 0; i < written * 2; ++i) {
            EXPECT_EQ(tail[i], 0.0f) << "value " << i;
        }
    }
    // ANCHOR_END: chain_tests

} // namespace
