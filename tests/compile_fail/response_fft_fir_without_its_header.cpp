// Copyright 2026 Timothy Place
//
// An FFT FIR's design is read by a header of its own.
// @relation(CAT-RESPONSE-016, scope=line)
// Expect: catenae: no response is read from this type
// Never: catenae: (a response is|a chain has|a design is|a controlled|only a|a control is|at_control|an FFT)

#include "catenae/fft_fir_design.h"
#ifdef CATENAE_CF_CONTROL
#include "catenae/fft_fir_response.h"
#endif
#include "catenae/response.h"

using spectrum = catenae::fft_fir_design<float, 17, 16>;

#ifdef CATENAE_CF_CONTROL
catenae::complex<float> read(const spectrum& design) noexcept;


catenae::complex<float> read(const spectrum& design) noexcept {
    return catenae::response_at(design, 0.1f);
}
#else
catenae::complex<float> read(const spectrum& design) noexcept;


catenae::complex<float> read(const spectrum& design) noexcept {
    return catenae::response_at(design, 0.1f);
}
#endif
