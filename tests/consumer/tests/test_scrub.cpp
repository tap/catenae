/// @file test_scrub.cpp
/// @brief The outside library's stage over catenae's line, through catenae's test support.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae_test/harness.h"
#include "outside/scrub.h"

namespace {

    bool same(float a, float b) {
        return std::memcmp(&a, &b, sizeof a) == 0;
    }

    // The generic harness over a stage that keeps a line, written and frozen.
    // @relation(CAT-OUTSIDE-001, CAT-STAGE-025, CAT-LINE-002, scope=function)
    TEST(outside_scrub, PassesTheGenericTests) {
        for (const bool frozen : {false, true}) {
            const outside::scrub<2> stage{{40u, 3.5f, 0.75f, frozen}};
            EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 200));
            EXPECT_TRUE(catenae_test::counts_are_exact(stage, 200));
            EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 300));
        }
    }

    // Written and standing still at d frames, it is its input d frames late.
    // @relation(CAT-LINE-003, CAT-LINE-006, scope=function)
    TEST(outside_scrub, StandingStillItIsItsInputLate) {
        const outside::scrub<1>  stage{{8u, 3.0f, 0.0f, false}};
        outside::scrub<1>::state st{};
        catenae::no_workspace    ws{};
        std::vector<float>       backing(stage.backing_size());
        stage.reset(st, backing);
        std::array<float, 20> in{};
        std::array<float, 20> out{};
        for (std::size_t n = 0; n < in.size(); ++n) {
            in[n] = static_cast<float>(n + 1);
        }
        EXPECT_EQ(stage.run(st, ws, in, out), in.size());
        for (std::size_t n = 0; n < out.size(); ++n) {
            EXPECT_TRUE(same(out[n], n >= 3 ? in[n - 3] : 0.0f)) << n;
        }
    }

    // Frozen, the line holds what it held and `write` stays; the point walks over it either way,
    // each read a frame the line holds, at the time it was written.
    // @relation(CAT-LINE-003, CAT-LINE-004, CAT-LINE-006, scope=function)
    TEST(outside_scrub, FrozenItReadsWhatTheLineHeld) {
        outside::scrub<1>        stage{{6u, 0.0f, 0.0f, false}};
        outside::scrub<1>::state st{};
        catenae::no_workspace    ws{};
        std::vector<float>       backing(stage.backing_size());
        stage.reset(st, backing);
        std::array<float, 11> in{};
        std::array<float, 11> out{};
        for (std::size_t n = 0; n < in.size(); ++n) {
            in[n] = static_cast<float>(100 + n); // the newest frame is 110
        }
        static_cast<void>(stage.run(st, ws, in, out));
        const std::uint32_t write = st.line.write;
        for (const float speed : {1.0f, -1.0f, 0.5f}) {
            stage.set_design({6u, 0.0f, speed, true});
            st.point = speed < 0.0f ? 6.0f : 0.0f;
            std::array<float, 6> held{};
            static_cast<void>(stage.run(st, ws, held, held));
            for (std::size_t n = 0; n < held.size(); ++n) {
                const float back =
                    speed < 0.0f ? 6.0f + (speed * static_cast<float>(n)) : speed * static_cast<float>(n);
                EXPECT_TRUE(same(held[n], 110.0f - back)) << speed << ' ' << n;
            }
            EXPECT_EQ(st.line.write, write);
        }
    }

    // Through a chain, its line bound at the chain's reset from the caller's storage.
    // @relation(CAT-CHAIN-025, CAT-LINE-002, scope=function)
    TEST(outside_scrub, ItsLineIsTheCallersInAChain) {
        const auto                      c = catenae::chain(outside::scrub<1>{{4u, 2.0f, 0.0f, false}});
        catenae::memory_of<decltype(c)> memory{};
        std::vector<float>              line(c.backing_sizes()[0], 9.0f);
        c.reset(memory.state, catenae::backing<outside::scrub<1>>(line));
        for (const float v : line) {
            EXPECT_TRUE(same(v, 0.0f));
        }
        const std::array<float, 5> in{1.0f, 2.0f, 3.0f, 4.0f, 5.0f};
        std::array<float, 5>       out{};
        c.process(memory, in, out);
        const std::array<float, 5> expect{0.0f, 0.0f, 1.0f, 2.0f, 3.0f};
        EXPECT_EQ(std::memcmp(out.data(), expect.data(), sizeof out), 0);
    }

} // namespace
