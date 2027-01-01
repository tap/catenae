// Copyright 2026 Timothy Place
//
// A design of a kind that is not read.
// @relation(CAT-RESPONSE-016, scope=line)
// Expect: catenae: no response is read from this type
// Never: catenae: (a response is|a chain has|a design is|a controlled|only a|a control is|at_control|an FFT)

#include "catenae/mix.h"
#include "catenae/response.h"

#ifdef CATENAE_CF_CONTROL
catenae::complex<float> read(const catenae::gain_design<float>& design) noexcept;


catenae::complex<float> read(const catenae::gain_design<float>& design) noexcept {
    return catenae::response_at(design, 0.1f);
}
#else
catenae::complex<float> read(const catenae::mix_design<float, 2, 2>& design) noexcept;


catenae::complex<float> read(const catenae::mix_design<float, 2, 2>& design) noexcept {
    return catenae::response_at(design, 0.1f);
}
#endif
