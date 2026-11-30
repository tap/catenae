/// @file test_rational_chain_reference_super_economy.cpp
/// @brief super_economy's 25 named chains against SampleRateTap's (tests/test_rational_chain_reference.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <gtest/gtest.h>

#include "catenae/profile.h"
#include "catenae/rational_chain.h"
#include "test_rational_chain_reference.h"

namespace {

    // float's floors against double, a fraction of the block's peak, measured on x86-64 (GCC 13,
    // the battery's contraction off) and pinned at twice.
    // Verifies CAT-RATIONAL-CHAIN-003.
    TEST(rational_chain_reference, SuperEconomyIsSampleRateTaps) {
        using catenae::super_economy;
        namespace r = catenae_test::rational_chain_reference;
        r::check<catenae::basic_up2_ratio3over2, super_economy>("up2_ratio3over2", 0, 4e-07);
        r::check<catenae::basic_up2_up2, super_economy>("up2_up2", 0, 2.9e-07);
        r::check<catenae::basic_up2_up3, super_economy>("up2_up3", 0, 4e-07);
        r::check<catenae::basic_up2_up4, super_economy>("up2_up4", 0, 3.6e-07);
        r::check<catenae::basic_up3_up4, super_economy>("up3_up4", 0, 3.2e-07);
        r::check<catenae::basic_up2_up6, super_economy>("up2_up6", 0, 5e-07);
        r::check<catenae::basic_up2_up4_up2, super_economy>("up2_up4_up2", 0, 3.7e-07);
        r::check<catenae::basic_up2_up8, super_economy>("up2_up8", 0, 4.1e-07);
        r::check<catenae::basic_up2_up3_up4, super_economy>("up2_up3_up4", 0, 4.5e-07);
        r::check<catenae::basic_up2_up4_up4, super_economy>("up2_up4_up4", 0, 4.5e-07);
        r::check<catenae::basic_up3_up4_up4, super_economy>("up3_up4_up4", 0, 4e-07);
        r::check<catenae::basic_up2_up6_up4, super_economy>("up2_up6_up4", 0, 6.1e-07);
        r::check<catenae::basic_up2_ratio4over3, super_economy>("up2_ratio4over3", 0, 3.6e-07);
        r::check<catenae::basic_ratio3over4_down2, super_economy>("ratio3over4_down2", 0, 1.8e-07);
        r::check<catenae::basic_down2_down2, super_economy>("down2_down2", 0, 2e-07);
        r::check<catenae::basic_down3_down2, super_economy>("down3_down2", 0, 1.7e-07);
        r::check<catenae::basic_down4_down2, super_economy>("down4_down2", 0, 2.2e-07);
        r::check<catenae::basic_down4_down3, super_economy>("down4_down3", 0, 2e-07);
        r::check<catenae::basic_down6_down2, super_economy>("down6_down2", 0, 1.9e-07);
        r::check<catenae::basic_down2_down4_down2, super_economy>("down2_down4_down2", 0, 2.6e-07);
        r::check<catenae::basic_down8_down2, super_economy>("down8_down2", 0, 3.1e-07);
        r::check<catenae::basic_down4_down3_down2, super_economy>("down4_down3_down2", 0, 1.4e-07);
        r::check<catenae::basic_down4_down4_down2, super_economy>("down4_down4_down2", 0, 1.5e-07);
        r::check<catenae::basic_down4_down4_down3, super_economy>("down4_down4_down3", 0, 1.2e-07);
        r::check<catenae::basic_down4_down6_down2, super_economy>("down4_down6_down2", 0, 1.4e-07);
    }

} // namespace
