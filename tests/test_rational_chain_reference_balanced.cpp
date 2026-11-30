/// @file test_rational_chain_reference_balanced.cpp
/// @brief balanced's 25 named chains against SampleRateTap's (tests/test_rational_chain_reference.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <gtest/gtest.h>

#include "catenae/profile.h"
#include "catenae/rational_chain.h"
#include "test_rational_chain_reference.h"

namespace {

    // float's floors against double, a fraction of the block's peak, measured on x86-64 (GCC 13,
    // the battery's contraction off) and pinned at twice.
    // Verifies CAT-RATIONAL-CHAIN-003.
    TEST(rational_chain_reference, BalancedIsSampleRateTaps) {
        using catenae::balanced;
        namespace r = catenae_test::rational_chain_reference;
        r::check<catenae::basic_up2_ratio3over2, balanced>("up2_ratio3over2", 2, 2.8e-07);
        r::check<catenae::basic_up2_up2, balanced>("up2_up2", 2, 2.7e-07);
        r::check<catenae::basic_up2_up3, balanced>("up2_up3", 2, 3.1e-07);
        r::check<catenae::basic_up2_up4, balanced>("up2_up4", 2, 2.9e-07);
        r::check<catenae::basic_up3_up4, balanced>("up3_up4", 2, 3.2e-07);
        r::check<catenae::basic_up2_up6, balanced>("up2_up6", 2, 4e-07);
        r::check<catenae::basic_up2_up4_up2, balanced>("up2_up4_up2", 2, 3.8e-07);
        r::check<catenae::basic_up2_up8, balanced>("up2_up8", 2, 3.7e-07);
        r::check<catenae::basic_up2_up3_up4, balanced>("up2_up3_up4", 2, 4e-07);
        r::check<catenae::basic_up2_up4_up4, balanced>("up2_up4_up4", 2, 4.8e-07);
        r::check<catenae::basic_up3_up4_up4, balanced>("up3_up4_up4", 2, 4.9e-07);
        r::check<catenae::basic_up2_up6_up4, balanced>("up2_up6_up4", 2, 5.2e-07);
        r::check<catenae::basic_up2_ratio4over3, balanced>("up2_ratio4over3", 2, 2.7e-07);
        r::check<catenae::basic_ratio3over4_down2, balanced>("ratio3over4_down2", 2, 2.2e-07);
        r::check<catenae::basic_down2_down2, balanced>("down2_down2", 2, 2.6e-07);
        r::check<catenae::basic_down3_down2, balanced>("down3_down2", 2, 2.6e-07);
        r::check<catenae::basic_down4_down2, balanced>("down4_down2", 2, 2.4e-07);
        r::check<catenae::basic_down4_down3, balanced>("down4_down3", 2, 3.4e-07);
        r::check<catenae::basic_down6_down2, balanced>("down6_down2", 2, 2e-07);
        r::check<catenae::basic_down2_down4_down2, balanced>("down2_down4_down2", 2, 2.8e-07);
        r::check<catenae::basic_down8_down2, balanced>("down8_down2", 2, 2.3e-07);
        r::check<catenae::basic_down4_down3_down2, balanced>("down4_down3_down2", 2, 2.7e-07);
        r::check<catenae::basic_down4_down4_down2, balanced>("down4_down4_down2", 2, 2.4e-07);
        r::check<catenae::basic_down4_down4_down3, balanced>("down4_down4_down3", 2, 1.3e-07);
        r::check<catenae::basic_down4_down6_down2, balanced>("down4_down6_down2", 2, 9.5e-08);
    }

} // namespace
