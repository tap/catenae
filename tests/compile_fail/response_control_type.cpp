// Copyright 2026 Timothy Place
//
// A control is in the type its stage takes one in.
// @relation(CAT-RESPONSE-016, scope=line)
// Expect: catenae: at_control\(\) takes a value
// Never: catenae: (a response is|a chain has|a design is|a controlled|only a|a control is|an FFT|no response)

#include "catenae/response.h"

float read(const catenae::svf_controlled_design<float, 1>& design) noexcept;


float read(const catenae::svf_controlled_design<float, 1>& design) noexcept {
#ifdef CATENAE_CF_CONTROL
    return catenae::group_delay_at(design, catenae::at_control(0.2f), 0.1f);
#else
    return catenae::group_delay_at(design, catenae::at_control(0.2), 0.1f);
#endif
}
