/// @file test_async_transparent.cpp
/// @brief The ROM bank `async_transparent` and the resampler over it against their pins
/// (tests/test_async_reference.h).
//
// Copyright 2026 Timothy Place

#include <gtest/gtest.h>

#include "catenae/async_bank.h"
#include "test_async_quality.h"
#include "test_async_reference.h"

namespace {

    // The tolerances: float row sums from 1, and the float and double resampler from the pinned float
    // output, measured on x86-64 (GCC 13, the battery's contraction off) and pinned at twice.

    // @relation(CAT-ASYNC-BANK-001, scope=function)
    TEST(async_reference, TransparentTablesReproduceTheirPins) {
        catenae_test::async_reference::check_tables<catenae::async_transparent>(3);
    }

    // @relation(CAT-ASYNC-BANK-002, scope=function)
    TEST(async_reference, TransparentRowsKeepTheirSums) {
        catenae_test::async_reference::check_row_sums<catenae::async_transparent>(1.2e-7);
    }

    // @relation(CAT-ASYNC-RESAMPLER-001, scope=function)
    TEST(async_reference, TransparentResamplerReproducesItsPins) {
        catenae_test::async_reference::check_resampler<catenae::async_transparent>(3, 1.8e-7, 8.4e-8);
    }

#ifndef CATENAE_TEST_EMULATED
    // The converter over this bank in every format, a 997 Hz sine at +200 ppm (the scenario of
    // tests/test_async_quality.h): floors 1 dB under what x86-64 measured (GCC 13, contraction
    // off; `ctest -R TransparentConverterQuality -V`), in float, double, q15, q31 and Q4.27; and against
    // the reference recorded for that scenario. The arithmetic is every target's, so the emulated
    // legs, where 40 s of a frame at a time takes minutes, leave it to the hosted ones.
    // @relation(CAT-ASYNC-006, scope=function)
    TEST(async_reference, TransparentConverterQuality) {
        catenae_test::async_quality::check<catenae::async_transparent>(3, {140.1, 171.3, 75.3, 167.0, 167.0});
    }
#endif

} // namespace
