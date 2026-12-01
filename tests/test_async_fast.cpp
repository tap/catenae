/// @file test_async_fast.cpp
/// @brief The ROM bank `async_fast` and the resampler over it against SampleRateTap's
/// (tests/test_async_reference.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <gtest/gtest.h>

#include "catenae/async_bank.h"
#include "test_async_quality.h"
#include "test_async_reference.h"

namespace {

    // The tolerances: float row sums from 1, and the float and double resampler from SampleRateTap's float
    // output, measured on x86-64 (GCC 13, the battery's contraction off) and pinned at twice.

    // Verifies CAT-ASYNC-BANK-001.
    TEST(async_reference, FastTablesAreSampleRateTaps) {
        catenae_test::async_reference::check_tables<catenae::async_fast>(0);
    }

    // Verifies CAT-ASYNC-BANK-002.
    TEST(async_reference, FastRowsKeepTheirSums) {
        catenae_test::async_reference::check_row_sums<catenae::async_fast>(7.1e-6);
    }

    // Verifies CAT-ASYNC-RESAMPLER-001.
    TEST(async_reference, FastResamplerIsSampleRateTaps) {
        catenae_test::async_reference::check_resampler<catenae::async_fast>(0, 1.8e-7, 1.4e-7);
    }

#ifndef CATENAE_TEST_EMULATED
    // The converter over this bank in every format, a 997 Hz sine at +200 ppm (the scenario of
    // tests/test_async_quality.h): floors 1 dB under what x86-64 measured (GCC 13, contraction
    // off; `ctest -R FastConverterQuality -V`), in float, double, q15, q31 and Q4.27; and against
    // SampleRateTap's converter in that scenario. The arithmetic is every target's, so the emulated
    // legs, where 40 s of a frame at a time takes minutes, leave it to the hosted ones.
    // Verifies CAT-ASYNC-006.
    TEST(async_reference, FastConverterQuality) {
        catenae_test::async_quality::check<catenae::async_fast>(0, {109.7, 109.7, 77.3, 109.7, 109.7});
    }
#endif

} // namespace
