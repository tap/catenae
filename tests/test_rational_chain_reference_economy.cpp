/// @file test_rational_chain_reference_economy.cpp
/// @brief economy's 25 named chains against SampleRateTap's (tests/test_rational_chain_reference.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <gtest/gtest.h>

#include "catenae/profile.h"
#include "catenae/rational_chain.h"
#include "test_rational_chain_reference.h"

namespace {

    // float's floors against double, a fraction of the block's peak, measured on x86-64 (GCC 13,
    // the battery's contraction off) and pinned at twice.
    // Verifies CAT-RATIONAL-CHAIN-003.
    TEST(rational_chain_reference, EconomyIsSampleRateTaps) {
        using catenae::economy;
        namespace r = catenae_test::rational_chain_reference;
        r::check<catenae::basic_up2_ratio3over2, economy>("up2_ratio3over2", 1, 2.9e-07);
        r::check<catenae::basic_up2_up2, economy>("up2_up2", 1, 2.9e-07);
        r::check<catenae::basic_up2_up3, economy>("up2_up3", 1, 2.9e-07);
        r::check<catenae::basic_up2_up4, economy>("up2_up4", 1, 2.6e-07);
        r::check<catenae::basic_up3_up4, economy>("up3_up4", 1, 3.3e-07);
        r::check<catenae::basic_up2_up6, economy>("up2_up6", 1, 3.7e-07);
        r::check<catenae::basic_up2_up4_up2, economy>("up2_up4_up2", 1, 3.2e-07);
        r::check<catenae::basic_up2_up8, economy>("up2_up8", 1, 4.2e-07);
        r::check<catenae::basic_up2_up3_up4, economy>("up2_up3_up4", 1, 4.2e-07);
        r::check<catenae::basic_up2_up4_up4, economy>("up2_up4_up4", 1, 4.7e-07);
        r::check<catenae::basic_up3_up4_up4, economy>("up3_up4_up4", 1, 4.5e-07);
        r::check<catenae::basic_up2_up6_up4, economy>("up2_up6_up4", 1, 4.8e-07);
        r::check<catenae::basic_up2_ratio4over3, economy>("up2_ratio4over3", 1, 2.5e-07);
        r::check<catenae::basic_ratio3over4_down2, economy>("ratio3over4_down2", 1, 2.1e-07);
        r::check<catenae::basic_down2_down2, economy>("down2_down2", 1, 1.8e-07);
        r::check<catenae::basic_down3_down2, economy>("down3_down2", 1, 1.8e-07);
        r::check<catenae::basic_down4_down2, economy>("down4_down2", 1, 2.5e-07);
        r::check<catenae::basic_down4_down3, economy>("down4_down3", 1, 2.5e-07);
        r::check<catenae::basic_down6_down2, economy>("down6_down2", 1, 2.3e-07);
        r::check<catenae::basic_down2_down4_down2, economy>("down2_down4_down2", 1, 2.2e-07);
        r::check<catenae::basic_down8_down2, economy>("down8_down2", 1, 2.8e-07);
        r::check<catenae::basic_down4_down3_down2, economy>("down4_down3_down2", 1, 2.2e-07);
        r::check<catenae::basic_down4_down4_down2, economy>("down4_down4_down2", 1, 1.6e-07);
        r::check<catenae::basic_down4_down4_down3, economy>("down4_down4_down3", 1, 1.2e-07);
        r::check<catenae::basic_down4_down6_down2, economy>("down4_down6_down2", 1, 1.7e-07);
    }

} // namespace
