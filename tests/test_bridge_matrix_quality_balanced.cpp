/// @file test_bridge_matrix_quality_balanced.cpp
/// @brief The coverage matrix's rows through bridge on tones at balanced
/// (tests/test_bridge_matrix_quality.h).
//
// Copyright 2026 Timothy Place

#include <gtest/gtest.h>

#include "catenae/profile.h"
#include "test_bridge_matrix_quality.h"

#if !defined(CATENAE_TEST_EMULATED)

namespace {

    // In float, then in double: every image and alias at or below -70 dB, the passband within
    // 0.01 dB a stage.
    //
    // @relation(CAT-BRIDGE-CHAIN-004, scope=function)
    TEST(bridge_matrix_quality, EveryRowMeetsBalanced) {
        catenae_test::bridge_matrix_quality::every_row_meets<float, catenae::balanced>();
        catenae_test::bridge_matrix_quality::every_row_meets<double, catenae::balanced>();
    }

} // namespace

#endif // !defined(CATENAE_TEST_EMULATED)
