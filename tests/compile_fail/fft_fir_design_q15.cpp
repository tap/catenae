// Copyright 2026 Timothy Place and the catenae contributors
// An FFT FIR design in q15, against one in q31: the FFT FIR is float, double, q31 or Q4.27.
// Verifies CAT-FFT-FIR-DESIGN-004.
// Expect: catenae: an FFT FIR design is float, double, q31 or q4_27
#include <cstddef>

#include "catenae/fft_fir_design.h"
#include "catenae/sample_format.h"

#ifdef CATENAE_CF_CONTROL
using cf_format = catenae::q31;
#else
using cf_format = catenae::q15;
#endif

std::size_t cf_bins();
std::size_t cf_bins() {
    return catenae::fft_fir_design<cf_format, 31, 32>::bins;
}
