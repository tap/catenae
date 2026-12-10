// Copyright 2026 Timothy Place
//
// A chain with a control feeding a junction: feeding carries no control.
// @relation(CAT-FEEDING-003, CAT-CONTROL-008, scope=line)
// Expect: catenae: feeding<> carries no control

#include <cstddef>

#include "catenae/feeding.h"
#include "catenae/gain.h"
#include "catenae/handoff.h"
#include "catenae_fixtures/controlled.h"

#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::chain(catenae::gain<float, 1>{0.5f, 0});
#else
constexpr auto k_chain = catenae::gain<float, 1>{0.5f, 0} | catenae_fixtures::swept<1>{};
#endif
using link_t = catenae::handoff<float, 1, 1024, 256, 64>;

std::size_t push_side(const link_t& link, link_t::state& link_state, catenae::feeding_state<decltype(k_chain)>& st,
                      catenae::feeding_workspace<decltype(k_chain)>& ws, catenae::span<const float> in) noexcept;


std::size_t push_side(const link_t& link, link_t::state& link_state, catenae::feeding_state<decltype(k_chain)>& st,
                      catenae::feeding_workspace<decltype(k_chain)>& ws, catenae::span<const float> in) noexcept {
    return catenae::feeding(link, link_state, k_chain, st, ws, in);
}
