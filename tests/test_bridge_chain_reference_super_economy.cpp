/// @file test_bridge_chain_reference_super_economy.cpp
/// @brief The coverage matrix's chains through bridge at super_economy against SampleRateTap's
/// (tests/test_bridge_chain_reference.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <gtest/gtest.h>

#include "catenae/profile.h"
#include "test_bridge_chain_reference.h"

namespace {

    // float's worst floor against double over the 90 rows, a fraction of the block's peak, measured on x86-64
    // (GCC 13, the battery's contraction off) and pinned at twice. Verifies CAT-BRIDGE-CHAIN-003.
    TEST(bridge_chain_reference, SuperEconomyIsSampleRateTaps) {
        catenae_test::bridge_chain_reference::check_profile<false, catenae::super_economy>(0, 6.5e-07);
    }

} // namespace
