/// @file test_trim.cpp
/// @brief The outside library's battery, through catenae's test support.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstring>

#include <gtest/gtest.h>

#include "catenae/gain.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "outside/trim.h"

namespace {

    // The generic harness, as catenae's own stages run it, on an image catenae_add_test_image made.
    // @relation(CAT-OUTSIDE-001, CAT-STAGE-009, CAT-STAGE-010, CAT-STAGE-011, CAT-STAGE-012, scope=function)
    TEST(outside_trim, PassesTheGenericTests) {
        const outside::trim<2> stage{48};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage));
    }

    // What it runs is its own code, in the image the offer made.
    // @relation(CAT-OUTSIDE-001, scope=function)
    TEST(outside_trim, IsItsInputTimesItsWord) {
        const outside::trim<1>     stage{16};
        outside::trim<1>::state    st{};
        catenae::no_workspace      ws{};
        const std::array<float, 3> in{1.0f, -0.5f, 0.25f};
        std::array<float, 3>       out{};
        EXPECT_EQ(stage.run(st, ws, in, out), 3u);
        const std::array<float, 3> expect{0.25f, -0.125f, 0.0625f};
        EXPECT_EQ(std::memcmp(out.data(), expect.data(), sizeof out), 0);
    }

    // Two of its stages, and one of catenae's, make one chain: it opted in, and the joints are
    // proven as catenae's own stages' are.
    // @relation(CAT-STAGE-008, CAT-CHAIN-001, scope=function)
    TEST(outside_trim, JoinsCatenaesStagesInAChain) {
        const auto strip = outside::trim<1>{32} | catenae::gain<float, 1>{0.5f, 0} | outside::trim<1>{64};
        catenae::memory_of<decltype(strip)> memory{};
        const std::array<float, 2>          in{1.0f, -1.0f};
        std::array<float, 2>                out{};
        strip.reset(memory.state);
        strip.process(memory, in, out);
        EXPECT_EQ(out[0], 0.25f);
        EXPECT_EQ(out[1], -0.25f);
    }

    // Its audit check is the library's own, and runs at audit only: the level reached it.
    // @relation(CAT-ABI-003, CAT-CHECK-007, scope=function)
    TEST(outside_trim, ItsWordIsCheckedAtAuditAlone) {
        if (CATENAE_CHECKS == CATENAE_CHECKS_AUDIT) {
            CATENAE_EXPECT_CHECK(catenae::check::invariant, static_cast<void>(outside::trim_word(65)));
        }
        else {
            CATENAE_EXPECT_NO_CHECK(static_cast<void>(outside::trim_word(64)));
        }
    }

} // namespace
