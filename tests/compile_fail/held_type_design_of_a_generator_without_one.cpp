// Copyright 2026 Timothy Place
//
// A design given, through the chain, to an emit whose generator has none: a holder takes the
// design of what it holds whole or not at all, so the emit has no set_design(). The refusal is
// the compiler's own. An emit of a tone takes one.
// @relation(CAT-EMIT-006, scope=line)
// Expect: no matching.*set_design|set_design.*no matching

#include "catenae/emit.h"
#include "catenae/tone.h"
#include "catenae_fixtures/controlled.h"

#ifdef CATENAE_CF_CONTROL
using generator_t = catenae::tone<float, 1>;
#else
using generator_t = catenae_fixtures::counter<1>;
#endif

void retune(catenae::chain<catenae::emit<1, generator_t>>& voice) noexcept;


void retune(catenae::chain<catenae::emit<1, generator_t>>& voice) noexcept {
    catenae::apply_design<generator_t>(voice, catenae::tone_design<float>{0.01, 0.5f, 0.0});
}
