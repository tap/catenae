/// @file test_rational_chain_reference_transparent.cpp
/// @brief transparent's 25 named chains against SampleRateTap's (tests/test_rational_chain_reference.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <gtest/gtest.h>

#include "catenae/profile.h"
#include "catenae/rational_chain.h"
#include "test_rational_chain_reference.h"

namespace {

    // float's floors against double, a fraction of the block's peak, measured on x86-64 (GCC 13,
    // the battery's contraction off) and pinned at twice.
    // Verifies CAT-RATIONAL-CHAIN-003.
    TEST(rational_chain_reference, TransparentIsSampleRateTaps) {
        using catenae::transparent;
        namespace r = catenae_test::rational_chain_reference;
        r::check<catenae::basic_up2_ratio3over2, transparent>("up2_ratio3over2", 3, 3.1e-07);
        r::check<catenae::basic_up2_up2, transparent>("up2_up2", 3, 3.7e-07);
        r::check<catenae::basic_up2_up3, transparent>("up2_up3", 3, 3.1e-07);
        r::check<catenae::basic_up2_up4, transparent>("up2_up4", 3, 4.8e-07);
        r::check<catenae::basic_up3_up4, transparent>("up3_up4", 3, 4.1e-07);
        r::check<catenae::basic_up2_up6, transparent>("up2_up6", 3, 4.3e-07);
        r::check<catenae::basic_up2_up4_up2, transparent>("up2_up4_up2", 3, 4.9e-07);
        r::check<catenae::basic_up2_up8, transparent>("up2_up8", 3, 4e-07);
        r::check<catenae::basic_up2_up3_up4, transparent>("up2_up3_up4", 3, 3.8e-07);
        r::check<catenae::basic_up2_up4_up4, transparent>("up2_up4_up4", 3, 5.6e-07);
        r::check<catenae::basic_up3_up4_up4, transparent>("up3_up4_up4", 3, 5.5e-07);
        r::check<catenae::basic_up2_up6_up4, transparent>("up2_up6_up4", 3, 5.6e-07);
        r::check<catenae::basic_up2_ratio4over3, transparent>("up2_ratio4over3", 3, 4.9e-07);
        r::check<catenae::basic_ratio3over4_down2, transparent>("ratio3over4_down2", 3, 3.7e-07);
        r::check<catenae::basic_down2_down2, transparent>("down2_down2", 3, 2.1e-07);
        r::check<catenae::basic_down3_down2, transparent>("down3_down2", 3, 2.9e-07);
        r::check<catenae::basic_down4_down2, transparent>("down4_down2", 3, 3.1e-07);
        r::check<catenae::basic_down4_down3, transparent>("down4_down3", 3, 3.8e-07);
        r::check<catenae::basic_down6_down2, transparent>("down6_down2", 3, 2.2e-07);
        r::check<catenae::basic_down2_down4_down2, transparent>("down2_down4_down2", 3, 3e-07);
        r::check<catenae::basic_down8_down2, transparent>("down8_down2", 3, 3e-07);
        r::check<catenae::basic_down4_down3_down2, transparent>("down4_down3_down2", 3, 2.3e-07);
        r::check<catenae::basic_down4_down4_down2, transparent>("down4_down4_down2", 3, 2.4e-07);
        r::check<catenae::basic_down4_down4_down3, transparent>("down4_down4_down3", 3, 2.2e-07);
        r::check<catenae::basic_down4_down6_down2, transparent>("down4_down6_down2", 3, 2e-07);
    }

} // namespace
