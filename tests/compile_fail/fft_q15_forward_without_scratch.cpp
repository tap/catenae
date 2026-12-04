// Copyright 2026 Timothy Place
//
// A q15 forward with no scratch, against one given its scratch.
// Requires: CATENAE_FFT_Q15=own
// @relation(CAT-FFT-010, scope=file)
// Expect: catenae: a q15 forward takes its scratch: forward\(frame, scratch\)

#include <array>
#include <cstdint>

#include "catenae/fft.h"
#include "catenae/sample_format.h"

void cf_fft_forward(std::array<catenae::complex<std::int16_t>, 257>& frame,
                    std::array<catenae::complex<std::int32_t>, 256>& scratch);


void cf_fft_forward(std::array<catenae::complex<std::int16_t>, 257>& frame,
                    std::array<catenae::complex<std::int32_t>, 256>& scratch) {
#ifdef CATENAE_CF_CONTROL
    catenae::fft_plan<catenae::q15>::of<512>().forward(frame, scratch);
#else
    static_cast<void>(scratch);
    catenae::fft_plan<catenae::q15>::of<512>().forward(frame);
#endif
}
