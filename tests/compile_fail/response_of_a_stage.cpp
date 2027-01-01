// Copyright 2026 Timothy Place
//
// A stage is read by its design.
// @relation(CAT-RESPONSE-016, scope=line)
// Expect: catenae: a response is read from a design and this is a stage
// Never: catenae: (a chain has|a design is|a controlled|only a|a control is|at_control|an FFT|no response)

#include "catenae/biquad.h"
#include "catenae/response.h"

catenae::complex<float> read(const catenae::biquad<float, 1, 1>& stage) noexcept;


catenae::complex<float> read(const catenae::biquad<float, 1, 1>& stage) noexcept {
#ifdef CATENAE_CF_CONTROL
    return catenae::response_at(stage.design(), 0.1f);
#else
    return catenae::response_at(stage, 0.1f);
#endif
}
