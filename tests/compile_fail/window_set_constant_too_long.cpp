// Copyright 2026 Timothy Place
//
// A named window's constant at 15360, a length of the FFT's set past the constants' 8192, against
// one at 7680: from_spec() builds the longer one.
// @relation(CAT-WINDOW-003, scope=line)
// Expect: catenae: a named window's constant is a power of two from 16 to 8192, or in float and

#include <cstddef>

#include "catenae/window.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_length = 7680;
#else
constexpr std::size_t cf_length = 15360;
#endif

float cf_middle();


float cf_middle() {
    return catenae::window_tables<float, catenae::window_shape::hann, cf_length>::values[cf_length / 4];
}
