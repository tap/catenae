// Copyright 2026 Timothy Place
//
// A design given, through the chain, to a steady of a stage that its design alone does not make, a
// feedback delay over a loop stage with no default constructor: the steady has no set_design().
// The way is the stage, through inner().
// @relation(CAT-STEADY-008, CAT-CHAIN-020, scope=line)
// Expect: catenae: apply_design\(\): the stage found has no set_design\(\) that takes this design

#include "catenae/chain.h"
#include "catenae/feedback_delay.h"
#include "catenae/steady.h"
#include "catenae/svf.h"

using echo_t = catenae::feedback_delay<float, 2, catenae::delay_read::hermite, catenae::svf<float, 2, 1>>;

void retune(catenae::chain<catenae::steady<echo_t>>& strip, const echo_t::design_type& design) noexcept;


void retune(catenae::chain<catenae::steady<echo_t>>& strip, const echo_t::design_type& design) noexcept {
#ifdef CATENAE_CF_CONTROL
    catenae::stage<echo_t>(strip).inner().set_design(design);
#else
    catenae::apply_design<echo_t>(strip, design);
#endif
}
