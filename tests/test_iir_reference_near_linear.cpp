/// @file test_iir_reference_near_linear.cpp
/// @brief The near-linear half-bands by 2 against SampleRateTap's (tests/test_iir_reference.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <gtest/gtest.h>

#include "catenae/iir_halfband.h"
#include "catenae/profile.h"
#include "test_iir_reference.h"

namespace {

    namespace r = catenae_test::iir_reference;
    using catenae::iir_phase;

    // Float's bounds are twice each profile's largest measured floor over its eight stages, the
    // run's frames as a fraction of their peak (the [ floor ] lines print them).

    // Verifies CAT-IIR-HALFBAND-004.
    TEST(iir_reference, NearLinearStagesAreSampleRateTaps) {
        r::check_profile<iir_phase::near_linear, catenae::super_economy>(0, 1.8e-7);
        r::check_profile<iir_phase::near_linear, catenae::economy>(1, 3.76e-7);
        r::check_profile<iir_phase::near_linear, catenae::balanced>(2, 3.06e-7);
        r::check_profile<iir_phase::near_linear, catenae::transparent>(3, 4.94e-7);
    }

} // namespace
