// Copyright 2026 Timothy Place and the catenae contributors
// A q15 plan of 512 given scratch of 257 entries of static extent, against 256.
// Verifies CAT-FFT-010.
// Requires: CATENAE_FFT_Q15=own
// Expect: catenae: a q15 FFT's scratch of length N holds N/2 entries
#include <array>
#include <cstddef>
#include <cstdint>

#include "catenae/fft.h"
#include "catenae/sample_format.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_entries = 256;
#else
constexpr std::size_t cf_entries = 257;
#endif

void cf_fft_forward(std::array<catenae::complex<std::int16_t>, 257>&        frame,
                    std::array<catenae::complex<std::int32_t>, cf_entries>& scratch);
void cf_fft_forward(std::array<catenae::complex<std::int16_t>, 257>&        frame,
                    std::array<catenae::complex<std::int32_t>, cf_entries>& scratch) {
    catenae::fft_plan<catenae::q15>::of<512>().forward(frame, scratch);
}
