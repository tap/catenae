/// @file test_iir_chain_reference_balanced.cpp
/// @brief balanced's recursive cascades against their pins (tests/test_iir_chain_reference.h).
//
// Copyright 2026 Timothy Place

#include <gtest/gtest.h>

#include "catenae/iir_halfband.h"
#include "catenae/profile.h"
#include "test_iir_chain_reference.h"

namespace {

    namespace r = catenae_test::iir_chain_reference;
    using catenae::iir_phase;

    // Float's bounds are twice the profile's largest measured floor over its six cascades in each
    // variant (the [ floor ] lines print them); the residue's is the cycling stage's stated 8 times
    // double's smallest normal, measured at 9.15e-308, 4.1 times it.

    // @relation(CAT-IIR-HALFBAND-005, scope=function)
    TEST(iir_chain_reference, NonlinearBalancedCascadesReproduceTheirPins) {
        r::check_profile<iir_phase::nonlinear, catenae::balanced>(2, 3.62e-7);
    }

    // @relation(CAT-IIR-HALFBAND-005, scope=function)
    TEST(iir_chain_reference, NearLinearBalancedCascadesReproduceTheirPins) {
        r::check_profile<iir_phase::near_linear, catenae::balanced>(2, 3.32e-7);
    }

} // namespace
