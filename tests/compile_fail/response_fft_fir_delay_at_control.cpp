// Copyright 2026 Timothy Place
//
// An FFT FIR has no control, and is asked for its delay at one: the control is what is said of it.
// @relation(CAT-RESPONSE-016, scope=line)
// Expect: catenae: only a controlled filter's design is read at a control
// Never: catenae: (a response is|a chain has|a design is|a controlled|an FFT FIR's|a control is|at_control|no response)

#include "catenae/fft_fir_response.h"
#include "catenae/response.h"

using spectrum = catenae::fft_fir_design<float, 17, 16>;

#ifdef CATENAE_CF_CONTROL
catenae::complex<float> read(const spectrum& design) noexcept;


catenae::complex<float> read(const spectrum& design) noexcept {
    return catenae::response_at(design, 0.1f);
}
#else
float read(const spectrum& design) noexcept;


float read(const spectrum& design) noexcept {
    return catenae::group_delay_at(design, catenae::at_control(0.25f), 0.1f);
}
#endif
