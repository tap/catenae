// Copyright 2026 Timothy Place and the catenae contributors
// A constant float plan of 131072 on vDSP, against one of 65536: vDSP's range here ends where its
// setup, made at load, ends (PLAN.md 7.2).
// Verifies CAT-FFT-004.
// Requires: CATENAE_FFT_F32=vdsp
// Expect: catenae: vDSP's FFT takes a power of two from 4 to 65536 here
#include <cstddef>

#include "catenae/fft.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_length = 65536;
#else
constexpr std::size_t cf_length = 131072;
#endif

std::size_t cf_fft_size();
std::size_t cf_fft_size() {
    return catenae::fft_plan<float>::of<cf_length>().size();
}
