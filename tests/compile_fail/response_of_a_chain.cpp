// Copyright 2026 Timothy Place
//
// A chain is read a stage at a time.
// @relation(CAT-RESPONSE-016, scope=line)
// Expect: catenae: a chain has no design to read
// Never: catenae: (a response is|a design is|a controlled|only a|a control is|at_control|an FFT|no response)

#include <utility>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/response.h"

using chain_t =
    decltype(std::declval<const catenae::gain<float, 1>&>() | std::declval<const catenae::gain<float, 1>&>());

catenae::complex<float> read(const chain_t& strip) noexcept;


catenae::complex<float> read(const chain_t& strip) noexcept {
#ifdef CATENAE_CF_CONTROL
    return catenae::response_at(catenae::stage<0>(strip).design(), 0.1f);
#else
    return catenae::response_at(strip, 0.1f);
#endif
}
