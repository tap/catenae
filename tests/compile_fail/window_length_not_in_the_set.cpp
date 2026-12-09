// Copyright 2026 Timothy Place
//
// A float window of 968 frames, a multiple of 8 but neither a power of two nor 2^k times 3, 5 or 15
// (968 = 8 x 121), against one of 960.
// @relation(CAT-WINDOW-004, scope=line)
// Expect: catenae: a window's length is a power of two from 16 to 65536, or in float and double

#include <cstddef>

#include "catenae/window.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_length = 960;
#else
constexpr std::size_t cf_length = 968;
#endif

std::size_t cf_size();


std::size_t cf_size() {
    return catenae::window_design<float, cf_length>::size;
}
