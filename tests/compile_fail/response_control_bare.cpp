// Copyright 2026 Timothy Place
//
// Two bare numbers do not say which is the control.
// @relation(CAT-RESPONSE-016, scope=line)
// Expect: catenae: a control is given as at_control
// Never: catenae: (a response is|a chain has|a design is|a controlled|only a|at_control|an FFT|no response)

#include "catenae/response.h"

catenae::complex<float> read(const catenae::svf_controlled_design<float, 1>& design) noexcept;


catenae::complex<float> read(const catenae::svf_controlled_design<float, 1>& design) noexcept {
#ifdef CATENAE_CF_CONTROL
    return catenae::response_at(design, catenae::at_control(0.2f), 0.1f);
#else
    return catenae::response_at(design, 0.2f, 0.1f);
#endif
}
