// Copyright 2026 Timothy Place
//
// A float STFT whose segment is 960, against one of 1024: the FFT takes 960, and the STFT holds
// back from it until the windows do.
// Requires: CATENAE_FFT_F32=own
// @relation(CAT-STFT-004, scope=line)
// Expect: catenae: an STFT's segment is a power of two until its windows take the FFT's other lengths

#include <cstddef>

#include "catenae/stft.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_segment = 1024;
#else
constexpr std::size_t cf_segment = 960;
#endif

std::size_t cf_bins();


std::size_t cf_bins() {
    return catenae::stft<float, cf_segment, cf_segment / 2, 1>::bins;
}
