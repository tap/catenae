// Copyright 2026 Timothy Place
//
// A design with no control is read at a frequency alone.
// @relation(CAT-RESPONSE-016, scope=line)
// Expect: catenae: only a controlled filter's design is read at a control
// Never: catenae: (a response is|a chain has|a design is|a controlled|a control is|at_control|an FFT|no response)

#include "catenae/response.h"

float read(const catenae::biquad_design<float, 1>& design) noexcept;


float read(const catenae::biquad_design<float, 1>& design) noexcept {
#ifdef CATENAE_CF_CONTROL
    return catenae::group_delay_at(design, 0.1f);
#else
    return catenae::group_delay_at(design, catenae::at_control(0.2f), 0.1f);
#endif
}
