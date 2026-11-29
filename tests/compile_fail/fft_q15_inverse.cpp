// Copyright 2026 Timothy Place and the catenae contributors
// A q15 inverse given its scratch, against a q31 one: a Q15 spectrum is for analysis only (D38).
// Verifies CAT-FFT-010.
// Expect: catenae: a q15 spectrum is for analysis only: it has no inverse \(D38\)
#include <array>
#include <cstdint>

#include "catenae/fft.h"
#include "catenae/sample_format.h"

#ifdef CATENAE_CF_CONTROL
using cf_format = catenae::q31;
#else
using cf_format = catenae::q15;
#endif

using cf_scratch = std::array<catenae::fft_plan<cf_format>::scratch_type, catenae::fft_scratch_size<cf_format>(512)>;

int cf_fft_inverse(std::array<catenae::complex<catenae::storage_t<cf_format>>, 257>& frame, cf_scratch& scratch);
int cf_fft_inverse(std::array<catenae::complex<catenae::storage_t<cf_format>>, 257>& frame, cf_scratch& scratch) {
    return catenae::fft_plan<cf_format>::of<512>().inverse(frame, scratch);
}
