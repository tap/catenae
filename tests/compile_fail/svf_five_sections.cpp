// Copyright 2026 Timothy Place
//
// A state-variable filter of five sections, by its stage: the design's message, and nothing after it that speaks of
// the stage.
// @relation(CAT-SVF-DESIGN-035, scope=line)
// Expect: catenae: an svf design has 1, 2, 3 or 4 sections
// Never: no member|no type named|incomplete type|undeclared|not declared|no matching

#include "catenae/svf.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t k_bytes = sizeof(catenae::svf<float, 2, 4>);
#else
constexpr std::size_t k_bytes = sizeof(catenae::svf<float, 2, 5>);
#endif

static_assert(k_bytes != 0, "used");
