// Copyright 2026 Timothy Place
//
// An FFT FIR's delay is its taps'.
// @relation(CAT-RESPONSE-016, scope=line)
// Expect: catenae: an FFT FIR's group delay is not read
// Never: catenae: (a response is|a chain has|a design is|a controlled|only a|a control is|at_control|no response)

#include "catenae/fft_fir_response.h"
#include "catenae/response.h"

using spectrum = catenae::fft_fir_design<float, 17, 16>;

#ifdef CATENAE_CF_CONTROL
float read(const catenae::fir_design<float, 17>& taps) noexcept;


float read(const catenae::fir_design<float, 17>& taps) noexcept {
    return catenae::group_delay_at(taps, 0.1f);
}
#else
float read(const spectrum& design) noexcept;


float read(const spectrum& design) noexcept {
    return catenae::group_delay_at(design, 0.1f);
}
#endif
