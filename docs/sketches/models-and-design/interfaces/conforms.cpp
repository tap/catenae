/// @file conforms.cpp
/// The instances the generated check is held to here; in the library they would be the battery's.
//
// Copyright 2026 Timothy Place

#include "interfaces.h"

#include <catenae/biquad_design.h>

static_assert(catenae_model::conforms<catenae::biquad<float, 2>>::value, "");
static_assert(catenae_model::conforms<catenae::biquad<double, 1, 3>>::value, "");
static_assert(catenae_model::conforms<catenae::biquad<catenae::q31, 2, 1, catenae::biquad_overflow::saturates>>::value, "");
static_assert(catenae_model::conforms<catenae::handoff<float, 2, 1024, 256, 256>>::value, "");
static_assert(catenae_model::conforms<catenae::handoff<catenae::q15, 1, 64, 16, 8>>::value, "");
static_assert(catenae_model::conforms<catenae::mailbox<catenae::biquad_design<float, 1>>>::value, "");

int main() {
    return 0;
}
