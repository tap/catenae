// Copyright 2026 Timothy Place and the catenae contributors
// A q31 forward given scratch, against a q15 one: only q15's forward widens its block.
// Verifies CAT-FFT-010.
// Expect: catenae: only a q15 forward takes scratch
#include <array>
#include <cstdint>

#include "catenae/fft.h"
#include "catenae/sample_format.h"

#ifdef CATENAE_CF_CONTROL
using cf_format = catenae::q15;
#else
using cf_format = catenae::q31;
#endif

void cf_fft_forward(std::array<catenae::complex<catenae::storage_t<cf_format>>, 257>& frame,
                    std::array<catenae::complex<std::int32_t>, 256>&                  scratch);
void cf_fft_forward(std::array<catenae::complex<catenae::storage_t<cf_format>>, 257>& frame,
                    std::array<catenae::complex<std::int32_t>, 256>&                  scratch) {
    catenae::fft_plan<cf_format>::of<512>().forward(frame, scratch);
}
