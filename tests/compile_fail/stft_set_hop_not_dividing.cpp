// Copyright 2026 Timothy Place
//
// A float STFT of segments of 960 frames, one every 500, against one every 320: a hop of a third
// divides the segment, and 500 does not.
// Requires: CATENAE_FFT_F32=own
// @relation(CAT-STFT-004, scope=line)
// Expect: catenae: an STFT's segment is a constant FFT length of its format .*, its hop dividing it

#include <cstddef>

#include "catenae/stft.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_hop = 320;
#else
constexpr std::size_t cf_hop = 500;
#endif

std::size_t cf_bins();


std::size_t cf_bins() {
    return catenae::stft<float, 960, cf_hop, 1>::bins;
}
