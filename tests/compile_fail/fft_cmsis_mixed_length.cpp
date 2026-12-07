// Copyright 2026 Timothy Place
//
// A constant float plan of 960 on CMSIS-DSP, against one of 1024: a back end has no transform at
// a length of the set, and the own engine does not stand in for it (PLAN.md 7.2).
// Requires: CATENAE_FFT_F32=cmsis
// @relation(CAT-FFT-004, scope=line)
// Expect: catenae: CMSIS-DSP's float FFT takes a power of two from 32 to 4096

#include <cstddef>

#include "catenae/fft.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_length = 1024;
#else
constexpr std::size_t cf_length = 960;
#endif

std::size_t cf_fft_size();


std::size_t cf_fft_size() {
    return catenae::fft_plan<float>::of<cf_length>().size();
}
