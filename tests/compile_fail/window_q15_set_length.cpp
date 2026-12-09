// Copyright 2026 Timothy Place
//
// A q15 window of 960 frames, against one of 1024: the FFT's set is float's and double's, and fixed
// point keeps the powers of two.
// @relation(CAT-WINDOW-004, scope=line)
// Expect: catenae: a window's length is a power of two from 16 to 65536, or in float and double

#include <cstddef>

#include "catenae/sample_format.h"
#include "catenae/window.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_length = 1024;
#else
constexpr std::size_t cf_length = 960;
#endif

std::size_t cf_size();


std::size_t cf_size() {
    return catenae::window_design<catenae::q15, cf_length>::size;
}
