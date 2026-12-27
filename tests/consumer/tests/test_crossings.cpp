/// @file test_crossings.cpp
/// @brief The outside library's analyzer, through catenae's test support.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/tap.h"
#include "catenae_test/analyzer_harness.h"
#include "catenae_test/harness.h"
#include "outside/crossings.h"
#include "outside/trim.h"

namespace {

    using meter = outside::crossings<2, 24>;

    // The generic tests, as catenae's own analyzers run them, and its tap's as a stage.
    // @relation(CAT-OUTSIDE-004, CAT-ANALYZER-003, CAT-ANALYZER-006, CAT-ANALYZER-007, scope=function)
    TEST(outside_crossings, PassesTheGenericTests) {
        EXPECT_TRUE(catenae_test::results_ignore_storage(meter{}));
        EXPECT_TRUE(catenae_test::results_complete_each_hop(meter{}));
        EXPECT_TRUE(catenae_test::reading_changes_nothing(meter{}));
        EXPECT_TRUE(catenae_test::splitting_gives_the_same_results(meter{}));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(catenae::tap{meter{}}));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(catenae::tap{meter{}}));
    }

    // Every result it completes over a signal, taken under a split: a model's to be compared with.
    // @relation(CAT-OUTSIDE-004, scope=function)
    TEST(outside_crossings, CountsEachHopsChangesOfSign) {
        // The first channel changes at every frame but the first, the second every third frame.
        std::vector<float> in;
        for (std::size_t n = 0; n < 9; ++n) {
            in.push_back(n % 2 == 0 ? 0.5f : -0.5f);
            in.push_back(n / 3 % 2 == 0 ? 0.0f : -0.25f);
        }
        const std::vector<std::array<std::uint32_t, 2>> expect{{{2u, 0u}}, {{3u, 1u}}, {{3u, 1u}}};
        const auto got = catenae_test::results_of(outside::crossings<2, 3>{}, in, 2, 5);
        EXPECT_TRUE(catenae_test::same_results(got, expect));
    }

    // In a chain by catenae's tap, after a stage of its own library, found by its type.
    // @relation(CAT-TAP-002, CAT-TAP-005, scope=function)
    TEST(outside_crossings, IsReadInAChain) {
        const auto                          strip = outside::trim<1>{32} | catenae::tap{outside::crossings<1, 4>{}};
        catenae::memory_of<decltype(strip)> memory{};
        const std::array<float, 4>          in{1.0f, -1.0f, -1.0f, 1.0f};
        std::array<float, 4>                out{};
        strip.reset(memory.state);
        strip.process(memory, in, out);
        const auto& tap = strip.stage<outside::crossings<1, 4>>();
        const auto& st  = strip.stage_state<outside::crossings<1, 4>>(memory.state);
        EXPECT_EQ(tap.results_ready(st), 1u);
        EXPECT_EQ(tap.result(st)[0], 2u);
        EXPECT_EQ(out[1], -0.5f);
    }

} // namespace
