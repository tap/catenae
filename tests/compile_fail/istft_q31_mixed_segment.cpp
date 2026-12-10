// Copyright 2026 Timothy Place
//
// A q31 inverse STFT whose segment is 960, against one of 1024: fixed point keeps the powers of two.
// @relation(CAT-STFT-004, scope=line)
// Expect: catenae: an STFT's segment is a constant FFT length of its format from 16 to 65536, in float and double also

#include <cstddef>

#include "catenae/sample_format.h"
#include "catenae/stft.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_segment = 1024;
#else
constexpr std::size_t cf_segment = 960;
#endif

std::size_t cf_quantum();


std::size_t cf_quantum() {
    return catenae::istft<catenae::q31, cf_segment, cf_segment / 2, 1>::output_quantum;
}
