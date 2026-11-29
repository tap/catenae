// Copyright 2026 Timothy Place and the catenae contributors
// A float forward given scratch of another static extent, against one of `fft_scratch_size`: every
// format's transform takes the scratch its engine needs, none on the own float engine.
// Verifies CAT-FFT-010.
// Expect: catenae: an FFT's scratch of length N holds fft_scratch_size<S>\(N\) entries
#include <array>
#include <cstddef>

#include "catenae/fft.h"
#include "catenae/sample_format.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t cf_entries = catenae::fft_scratch_size<float>(512);
#else
constexpr std::size_t cf_entries = catenae::fft_scratch_size<float>(512) + 1u;
#endif

void cf_fft_forward(std::array<catenae::complex<float>, 257>&                       frame,
                    std::array<catenae::fft_plan<float>::scratch_type, cf_entries>& scratch);
void cf_fft_forward(std::array<catenae::complex<float>, 257>&                       frame,
                    std::array<catenae::fft_plan<float>::scratch_type, cf_entries>& scratch) {
    catenae::fft_plan<float>::of<512>().forward(frame, scratch);
}
