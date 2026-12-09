// Copyright 2026 Timothy Place
//
// A number as an operand of |.
// @relation(CAT-CHAIN-001, CAT-LIB-016, scope=line)
// Expect: catenae: both sides of \| are stages

#include "catenae/gain.h"

void formed() noexcept;


void formed() noexcept {
#ifdef CATENAE_CF_CONTROL
    static_cast<void>(catenae::gain<float, 1>{1.0f, 0} | catenae::gain<float, 1>{0.5f, 0});
#else
    catenae::gain<float, 1>{1.0f, 0} | 3;
#endif
}
