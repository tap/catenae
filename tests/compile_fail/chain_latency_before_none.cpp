// Copyright 2026 Timothy Place
//
// The latency ahead of a stage the chain does not have: no member of the type or the name, no
// stage with a control that answers, and no holder of one.
// @relation(CAT-CHAIN-023, scope=line)
// Expect: catenae: latency_before<T>\(\): this chain has no stage of type T, none named T and no emit.*its controls

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/tone.h"

constexpr auto k_chain = catenae::delay<float, 1, 4>{} | catenae::gain<float, 1>{0.5f, 0};

float ahead() noexcept;


float ahead() noexcept {
#ifdef CATENAE_CF_CONTROL
    return k_chain.latency_before<catenae::gain<float, 1>>().nominal;
#else
    return k_chain.latency_before<catenae::tone<float, 1>>().nominal;
#endif
}
