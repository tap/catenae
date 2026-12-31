/// @file test_settle.cpp
/// @brief The outside library's recursive stage, and its check of the thread's setting.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>

#include <gtest/gtest.h>

#include "catenae/compiler.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"
#include "outside/settle.h"

namespace {

    // @relation(CAT-OUTSIDE-001, CAT-STAGE-009, CAT-STAGE-010, CAT-STAGE-011, CAT-STAGE-012, scope=function)
    TEST(outside_settle, PassesTheGenericTests) {
        const outside::settle<2> stage{};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage));
    }

    // Its tail, from full scale, under the build's setting: the last frame of it and all after are 0.
    // @relation(CAT-STAGE-019, scope=function)
    TEST(outside_settle, IsSilentPastItsTail) {
        const outside::settle<1>     stage{};
        outside::settle<1>::state    st{{1.0f}};
        catenae::no_workspace        ws{};
        constexpr std::size_t        tail = outside::settle<1>::tail_frames();
        const std::array<float, 160> zeros{};
        std::array<float, 160>       out{};
        stage.run(st, ws, zeros, out);
        EXPECT_EQ(out[0], 0.5f);
        for (std::size_t i = tail - 1; i < out.size(); ++i) {
            EXPECT_EQ(out[i], 0.0f) << "frame " << i;
        }
        EXPECT_LE(out[outside::settle<1>::practical_tail_frames() - 1], 1.0e-6f);
    }

    // On a thread whose setting is not the build's, its run is stopped at the audit level and not at
    // boundary, as the library's own recursive stages' are; where no bit governs a float, neither is.
    // @relation(CAT-COMPILER-005, CAT-CHECK-007, scope=function)
    TEST(outside_settle, ChecksTheFlushToZeroSettingAtAuditAlone) {
        const outside::settle<1>  stage{};
        outside::settle<1>::state st{};
        catenae::no_workspace     ws{};
        std::array<float, 8>      buffer{};
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(stage.run(st, ws, buffer, buffer)));
        const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
        if (CATENAE_CHECKS == CATENAE_CHECKS_AUDIT && !catenae::flush_to_zero_as_stated<float>()) {
            CATENAE_EXPECT_CHECK(catenae::check::flush_to_zero, static_cast<void>(stage.run(st, ws, buffer, buffer)));
        }
        else {
            CATENAE_EXPECT_NO_CHECK(static_cast<void>(stage.run(st, ws, buffer, buffer)));
        }
    }

} // namespace
