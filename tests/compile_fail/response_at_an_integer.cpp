// Copyright 2026 Timothy Place
//
// A frequency is a float or a double.
// @relation(CAT-RESPONSE-016, scope=line)
// Expect: catenae: a design is read at a frequency
// Never: catenae: (a response is|a chain has|a controlled|only a|a control is|at_control|an FFT|no response)

#include "catenae/response.h"

catenae::complex<float> read(const catenae::biquad_design<float, 1>& design) noexcept;


catenae::complex<float> read(const catenae::biquad_design<float, 1>& design) noexcept {
#ifdef CATENAE_CF_CONTROL
    return catenae::response_at(design, 0.0f);
#else
    return catenae::response_at(design, 0);
#endif
}
