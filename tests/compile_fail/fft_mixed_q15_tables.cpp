// Copyright 2026 Timothy Place
//
// The q15 constant tables of 960, against those of 1024: fixed point keeps the powers of two.
// Requires: CATENAE_FFT_Q15=own
// @relation(CAT-FFT-004, scope=line)
// Expect: catenae: an FFT's constant tables are, in float and double, a power of two from 4 to 65536 or 2\^k times 3

#include <cstddef>

#include "catenae/fft.h"
#include "catenae/sample_format.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_length = 1024;
#else
constexpr std::size_t cf_length = 960;
#endif

std::size_t cf_fft_table_size();


std::size_t cf_fft_table_size() {
    return catenae::fft_tables<catenae::q15, cf_length>::values.size();
}
