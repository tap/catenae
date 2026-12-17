// Copyright 2026 Timothy Place
//
// An emit's design() asked with a template argument of its own, another generator's type: the
// two members take no type but the held one, so a holder with no design cannot be asked for
// another's. The refusal is the compiler's own. Asked plainly of an emit that has one, it
// compiles.
// @relation(CAT-EMIT-006, scope=line)
// Expect: no matching.*design|design.*no matching

#include "catenae/emit.h"
#include "catenae/tone.h"
#include "catenae_fixtures/controlled.h"

using tone_t = catenae::tone<float, 1>;

double frequency() noexcept;


double frequency() noexcept {
#ifdef CATENAE_CF_CONTROL
    return catenae::emit<1, tone_t>{tone_t{0.01, 0.5f}}.design().frequency;
#else
    return catenae::emit<1, catenae_fixtures::counter<1>>{}.design<tone_t>().frequency;
#endif
}
