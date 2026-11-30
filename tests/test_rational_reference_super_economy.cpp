/// @file test_rational_reference_super_economy.cpp
/// @brief super_economy's sixteen stages against SampleRateTap's (tests/test_rational_reference.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <gtest/gtest.h>

#include "catenae/profile.h"
#include "test_rational_reference.h"

namespace {

    // float's floors against double, a fraction of the block's peak, measured on x86-64 (GCC 13, the battery's
    // contraction off) and pinned at twice, in the fingerprints' order: up 2, down 2, ... up 8, down 8, then 3/2, 2/3,
    // 4/3, 3/4, 8/3, 3/8. Verifies CAT-RESAMPLE-005.
    TEST(rational_reference, SuperEconomyIsSampleRateTaps) {
        catenae_test::rational_reference::check_profile<catenae::super_economy>(
            0, {2.4e-07, 1.4e-07, 2e-07, 2.1e-07, 2.1e-07, 2.1e-07, 2.5e-07, 3.5e-07, 2.4e-07, 3e-07, 2.1e-07, 3.2e-07,
                2e-07, 2.4e-07, 2.3e-07, 2.2e-07});
    }

} // namespace
