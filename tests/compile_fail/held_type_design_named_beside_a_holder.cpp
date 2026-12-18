// Copyright 2026 Timothy Place
//
// A design given by a generator's type where an emit with no name holds one and a second emit
// is named by that type: both would take the design, so the call is refused and reaches
// neither. With the first emit named, the type finds the one it names.
// @relation(CAT-CHAIN-020, CAT-EMIT-005, scope=line)
// Expect: catenae: stage<T>\(\): T is the type or the name of one stage of this chain, and an emit.*holder a name

#include "catenae/emit.h"
#include "catenae/named.h"
#include "catenae/overlay.h"
#include "catenae/tone.h"

using tone_t = catenae::tone<float, 1>;
struct lower;

#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::name<lower>(catenae::emit{tone_t{0.01, 0.5f}})
                         | catenae::name<tone_t>(catenae::overlay{tone_t{0.02, 0.25f}});
#else
constexpr auto k_chain =
    catenae::emit{tone_t{0.01, 0.5f}} | catenae::name<tone_t>(catenae::overlay{tone_t{0.02, 0.25f}});
#endif

void retune(decltype(k_chain)& chain) noexcept;


void retune(decltype(k_chain)& chain) noexcept {
    auto copy = chain;
    catenae::apply_design<tone_t>(copy, tone_t::design_type{0.03, 0.5f, 0.0});
}
