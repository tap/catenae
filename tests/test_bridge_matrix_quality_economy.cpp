/// @file test_bridge_matrix_quality_economy.cpp
/// @brief The coverage matrix's rows through bridge on tones at economy, and the 70 dB tier's
/// chains from an impulse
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
    TEST(bridge_matrix_quality, EveryRowMeetsEconomy) {
        catenae_test::bridge_matrix_quality::every_row_meets<float, catenae::economy>();
        catenae_test::bridge_matrix_quality::every_row_meets<double, catenae::economy>();
    }

    // Each row's chain at the 70 dB tier counts exactly, peaks within half a frame of the row's
    // latency, and is silent once flushed.
    //
    // @relation(CAT-BRIDGE-CHAIN-002, scope=function)
    TEST(bridge_matrix_quality, EveryRowStreamsExactlyAndPeaksAtItsLatencyAtTheSeventyDecibelTier) {
        catenae_test::bridge_matrix_quality::every_row_streams<catenae::economy>();
    }

} // namespace

#endif // !defined(CATENAE_TEST_EMULATED)
