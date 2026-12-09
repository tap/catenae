// Copyright 2026 Timothy Place
//
// A constant float plan of 20480 = 2^12 x 5, the first length of the set past the constants' 16384,
// against one of 15360: a plan made at run time takes it, a constant does not.
// Requires: CATENAE_FFT_F32=own
// @relation(CAT-FFT-004, scope=line)
// Expect: catenae: an FFT's constant tables are, in float and double, a power of two from 4 to 65536 or 2\^k times 3

#include <cstddef>

#include "catenae/fft.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_length = 15360;
#else
constexpr std::size_t cf_length = 20480;
#endif

std::size_t cf_fft_length();


std::size_t cf_fft_length() {
    return catenae::fft_plan<float>::of<cf_length>().size();
}
