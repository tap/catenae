/// @file test_iir_cascade_reference_super_economy.cpp
/// @brief super_economy's recursive cascades by 6, 12 and 24 against their pins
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
    // variant (the [ floor ] lines print them).

    // @relation(CAT-IIR-CASCADE-002, scope=function)
    TEST(iir_cascade_reference, NonlinearSuperEconomyCascadesReproduceTheirPins) {
        r::check_profile_by3<iir_phase::nonlinear, catenae::super_economy>(0, 3.34e-7);
    }

    // @relation(CAT-IIR-CASCADE-002, scope=function)
    TEST(iir_cascade_reference, NearLinearSuperEconomyCascadesReproduceTheirPins) {
        r::check_profile_by3<iir_phase::near_linear, catenae::super_economy>(0, 3.68e-7);
    }

} // namespace
