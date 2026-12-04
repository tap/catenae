/// @file test_async_program.cpp
/// @brief The ROM bank `async_program` and the resampler over it against their pins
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
    TEST(async_reference, ProgramTablesReproduceTheirPins) {
        catenae_test::async_reference::check_tables<catenae::async_program>(2);
    }

    // @relation(CAT-ASYNC-BANK-002, scope=function)
    TEST(async_reference, ProgramRowsKeepTheirSums) {
        catenae_test::async_reference::check_row_sums<catenae::async_program>(1.3e-7);
    }

    // @relation(CAT-ASYNC-RESAMPLER-001, scope=function)
    TEST(async_reference, ProgramResamplerReproducesItsPins) {
        catenae_test::async_reference::check_resampler<catenae::async_program>(2, 1.2e-7, 1.1e-7);
    }

#ifndef CATENAE_TEST_EMULATED
    // The converter over this bank in every format, a 997 Hz sine at +200 ppm (the scenario of
    // tests/test_async_quality.h): floors 1 dB under what x86-64 measured (GCC 13, contraction
    // off; `ctest -R ProgramConverterQuality -V`), in float, double, q15, q31 and Q4.27; and against
    // the reference recorded for that scenario. The arithmetic is every target's, so the emulated
    // legs, where 40 s of a frame at a time takes minutes, leave it to the hosted ones.
    // @relation(CAT-ASYNC-006, scope=function)
    TEST(async_reference, ProgramConverterQuality) {
        catenae_test::async_quality::check<catenae::async_program>(2, {135.8, 137.1, 76.8, 137.1, 137.1});
    }
#endif

} // namespace
