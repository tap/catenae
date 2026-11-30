/// @file test_async_program.cpp
/// @brief The ROM bank `async_program` and the resampler over it against SampleRateTap's
/// (tests/test_async_reference.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <gtest/gtest.h>

#include "catenae/async_bank.h"
#include "test_async_reference.h"

namespace {

    // The tolerances: float row sums from 1, and the float and double resampler from SampleRateTap's float
    // output, measured on x86-64 (GCC 13, the battery's contraction off) and pinned at twice.

    // Verifies CAT-ASYNC-BANK-001.
    TEST(async_reference, ProgramTablesAreSampleRateTaps) {
        catenae_test::async_reference::check_tables<catenae::async_program>(2);
    }

    // Verifies CAT-ASYNC-BANK-002.
    TEST(async_reference, ProgramRowsKeepTheirSums) {
        catenae_test::async_reference::check_row_sums<catenae::async_program>(1.3e-7);
    }

    // Verifies CAT-ASYNC-RESAMPLER-001.
    TEST(async_reference, ProgramResamplerIsSampleRateTaps) {
        catenae_test::async_reference::check_resampler<catenae::async_program>(2, 1.2e-7, 1.1e-7);
    }

} // namespace
