/// @file test_iir_cascade_reference_transparent.cpp
/// @brief transparent's recursive cascades by 6, 12 and 24 against their pins
/// (tests/test_iir_chain_reference.h).
//
// Copyright 2026 Timothy Place

#include <gtest/gtest.h>

#include "catenae/iir_cascade.h"
#include "catenae/profile.h"
#include "test_iir_chain_reference.h"

namespace {

    namespace r = catenae_test::iir_chain_reference;
    using catenae::iir_phase;

    // Float's bounds are twice the profile's largest measured floor over its six cascades in each
    // variant (the [ floor ] lines print them); the residue's is the cycling stage's stated 8 times
    // double's smallest normal, measured at 9.31e-308, 4.2 times it.

    // @relation(CAT-IIR-CASCADE-002, scope=function)
    TEST(iir_cascade_reference, NonlinearTransparentCascadesReproduceTheirPins) {
        r::check_profile_by3<iir_phase::nonlinear, catenae::transparent>(3, 4.74e-7);
    }

    // @relation(CAT-IIR-CASCADE-002, scope=function)
    TEST(iir_cascade_reference, NearLinearTransparentCascadesReproduceTheirPins) {
        r::check_profile_by3<iir_phase::near_linear, catenae::transparent>(3, 5.92e-7);
    }

} // namespace
