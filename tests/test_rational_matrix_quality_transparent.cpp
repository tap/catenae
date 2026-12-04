/// @file test_rational_matrix_quality_transparent.cpp
/// @brief The coverage matrix's rows within a family on tones at transparent, and the 120 dB
/// tier's chains from an impulse (tests/test_rational_matrix_quality.h).
//
// Copyright 2026 Timothy Place

#include <gtest/gtest.h>

#include "catenae/profile.h"
#include "test_rational_matrix_quality.h"

#if !defined(CATENAE_TEST_EMULATED)

namespace {

    // In float, then in double: every image and alias at or below -120 dB, the passband within
    // 0.0001 dB a stage.
    //
    // @relation(CAT-RATIONAL-CHAIN-004, scope=function)
    TEST(rational_matrix_quality, EveryRowMeetsTransparent) {
        catenae_test::rational_matrix_quality::every_row_meets<float, catenae::transparent>();
        catenae_test::rational_matrix_quality::every_row_meets<double, catenae::transparent>();
    }

    // Each row's chain at the 120 dB tier counts exactly, peaks within half a frame of the row's
    // latency, and is silent once flushed.
    //
    // @relation(CAT-RATIONAL-CHAIN-002, CAT-RESAMPLE-003, scope=function)
    TEST(rational_matrix_quality, EveryRowStreamsExactlyAndPeaksAtItsLatencyAtTheOneHundredAndTwentyDecibelTier) {
        catenae_test::rational_matrix_quality::every_row_streams<catenae::transparent>();
    }

} // namespace

#endif // !defined(CATENAE_TEST_EMULATED)
