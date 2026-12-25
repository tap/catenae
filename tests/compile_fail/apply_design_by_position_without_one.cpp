// Copyright 2026 Timothy Place
//
// A design given by position to a stage that has none, a delay: catenae's own words, as by type.
// The gain beside it takes one.
// @relation(CAT-CHAIN-020, scope=line)
// Expect: catenae: apply_design\(\): the stage found has no set_design\(\) that takes this design

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/gain.h"

using gain_t  = catenae::gain<float, 2>;
using strip_t = catenae::chain<catenae::delay<float, 2, 8>, gain_t>;

void retune(strip_t& strip, const gain_t::design_type& design) noexcept;


void retune(strip_t& strip, const gain_t::design_type& design) noexcept {
#ifdef CATENAE_CF_CONTROL
    catenae::apply_design<1>(strip, design);
#else
    catenae::apply_design<0>(strip, design);
#endif
}
