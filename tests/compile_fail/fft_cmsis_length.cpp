// Copyright 2026 Timothy Place and the catenae contributors
// A constant float plan of 16 on CMSIS-DSP, against one of 32: a length outside a back end's range
// does not compile (PLAN.md 7.2, no silent fallback).
// Verifies CAT-FFT-004.
// Requires: CATENAE_FFT_F32=cmsis
// Expect: catenae: CMSIS-DSP's float FFT takes a power of two from 32 to 4096
#include <cstddef>

#include "catenae/fft.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_length = 32;
#else
constexpr std::size_t cf_length = 16;
#endif

std::size_t cf_fft_size();
std::size_t cf_fft_size() {
    return catenae::fft_plan<float>::of<cf_length>().size();
}
