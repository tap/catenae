/// @file test_control_harness.cpp
/// @brief The generic harness's checks of a stage with a control or an event, each failing on
/// the fixture broken in the one way it exists to find (docs/contracts/control.md).
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <cstddef>
#include <limits>
#include <tuple>

#include <gtest/gtest.h>

#include "catenae_fixtures/controlled.h"
#include "catenae_test/harness.h"

namespace {

    using catenae_fixtures::flaw;
    using catenae_fixtures::swept;

    /// A control that moves every frame, no two neighbouring frames alike, inside [0, 4].
    float moving(std::size_t i) {
        return 2.0f + 1.5f * std::sin(0.37f * static_cast<float>(i)) + 0.001f * static_cast<float>(i % 7);
    }

    /// A control that leaves the range both ways, and is not a number at some frames.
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

    const auto k_moving = catenae_test::signals(moving);
    const auto k_steady = catenae_test::signals([](std::size_t) { return 2.5f; });
    const auto k_rest   = catenae_test::signals([](std::size_t) { return 1.0f; });
    const auto k_clamp  = std::make_tuple(catenae_fixtures::swept_clamp);

    /// The event of an envelope: its trigger.
    const auto k_trigger = std::make_tuple([](const auto& stage, auto& st) { stage.trigger(st); });


    // @relation(CAT-CONTROL-009, CAT-STAGE-021, CAT-STAGE-023, scope=function)
    TEST(control_harness, EveryCheckPassesOnAGoodStage) {
        const swept<2> stage{};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 1000, k_moving));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 2000, k_moving));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64, k_moving));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 1500, k_moving));
        EXPECT_TRUE(
            catenae_test::steady_control_is_its_design(stage, k_steady, catenae_fixtures::fixed_delay<2>{2.5f}, 0.0));
        EXPECT_TRUE(catenae_test::held_is_run_repeating(stage, k_moving, k_rest));
        EXPECT_TRUE(catenae_test::wild_control_is_clamped(stage, catenae_test::signals(wild), k_clamp));
        EXPECT_TRUE(catenae_test::events_are_exact_at_a_split(catenae_fixtures::envelope<2>{}, k_trigger));
        EXPECT_TRUE(catenae_test::events_are_exact_at_a_split(catenae_fixtures::envelope<1>{}, k_trigger));
    }


    // @relation(CAT-CONTROL-009, scope=function)
    TEST(control_harness, AnySplitFindsAStageThatReadsItsCallsCut) {
        EXPECT_FALSE(catenae_test::splitting_is_bit_exact(swept<2, flaw::cut>{}, 1500, k_moving));
    }


    // @relation(CAT-CONTROL-009, scope=function)
    TEST(control_harness, ASteadyControlFindsAStageThatIsNotItsDesign) {
        EXPECT_FALSE(catenae_test::steady_control_is_its_design(swept<2, flaw::scaled>{}, k_steady,
                                                                catenae_fixtures::fixed_delay<2>{2.5f}, 0.0));
    }


    // @relation(CAT-CONTROL-009, CAT-STAGE-021, scope=function)
    TEST(control_harness, TheHeldFormFindsAStageHeldAtRest) {
        EXPECT_FALSE(catenae_test::held_is_run_repeating(swept<2, flaw::held_at_rest>{}, k_moving, k_rest));
    }


    // @relation(CAT-CONTROL-009, scope=function)
    TEST(control_harness, AWildControlFindsAStageThatDoesNotClamp) {
        EXPECT_FALSE(
            catenae_test::wild_control_is_clamped(swept<2, flaw::unclamped>{}, catenae_test::signals(wild), k_clamp));
    }


    // @relation(CAT-CONTROL-009, scope=function)
    TEST(control_harness, AResetFindsAStageThatReadsItsStorage) {
        EXPECT_FALSE(catenae_test::reset_ignores_storage(swept<2, flaw::reset_reads>{}, 1000, k_moving));
    }


    // @relation(CAT-CONTROL-009, CAT-STAGE-023, scope=function)
    TEST(control_harness, ASplitFindsAnEventOnTheCallsGrid) {
        EXPECT_FALSE(catenae_test::events_are_exact_at_a_split(catenae_fixtures::envelope<2, true>{}, k_trigger));
    }


    // Each broken fixture fails only its own check: the others pass on it, so that each failure
    // above is that check's finding and not another's.
    // @relation(CAT-CONTROL-009, scope=function)
    TEST(control_harness, EachFlawIsFoundByItsOwnCheckAlone) {
        EXPECT_TRUE(catenae_test::reset_ignores_storage(swept<2, flaw::cut>{}, 1000, k_moving));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(swept<2, flaw::scaled>{}, 1500, k_moving));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(swept<2, flaw::held_at_rest>{}, 1500, k_moving));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(swept<2, flaw::unclamped>{}, 1500, k_moving));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(swept<2, flaw::reset_reads>{}, 1500, k_moving));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(catenae_fixtures::envelope<2, true>{}));
    }

} // namespace
