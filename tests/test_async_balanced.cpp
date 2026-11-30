/// @file test_async_balanced.cpp
/// @brief The ROM bank `async_balanced` and the resampler over it against SampleRateTap's
/// (tests/test_async_reference.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <gtest/gtest.h>

#include "catenae/async_bank.h"
#include "test_async_reference.h"

namespace {

    // The tolerances: float row sums from 1, and the float and double resampler from SampleRateTap's float
    // output, measured on x86-64 (GCC 13, the battery's contraction off) and pinned at twice.

    // Verifies CAT-ASYNC-BANK-001.
    TEST(async_reference, BalancedTablesAreSampleRateTaps) {
        catenae_test::async_reference::check_tables<catenae::async_balanced>(1);
    }

    // Verifies CAT-ASYNC-BANK-002.
    TEST(async_reference, BalancedRowsKeepTheirSums) {
        catenae_test::async_reference::check_row_sums<catenae::async_balanced>(1.2e-7);
    }

    // Verifies CAT-ASYNC-RESAMPLER-001.
    TEST(async_reference, BalancedResamplerIsSampleRateTaps) {
        catenae_test::async_reference::check_resampler<catenae::async_balanced>(1, 2.1e-7, 9e-8);
    }

} // namespace
