// Copyright 2026 Timothy Place
//
// The constant tables of a length that is a multiple of 8 but neither a power of two nor 2^k times
// 3, 5 or 15 (968 = 8 x 121), against those of 960.
// Requires: CATENAE_FFT_F32=own
// @relation(CAT-FFT-004, scope=line)
// Expect: catenae: an FFT's constant tables are, in float and double, a power of two from 4 to 65536 or 2\^k times 3

#include <cstddef>

#include "catenae/fft.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_length = 960;
#else
constexpr std::size_t cf_length = 968;
#endif

std::size_t cf_fft_table_size();


std::size_t cf_fft_table_size() {
    return catenae::fft_tables<float, cf_length>::values.size();
}
