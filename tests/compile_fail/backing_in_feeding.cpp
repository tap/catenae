// Copyright 2026 Timothy Place
//
// A chain with a backing feeding a junction, whose state the push side resets.
// @relation(CAT-CHAIN-031, scope=line)
// Expect: catenae: feeding<> carries no backing

#include <cstddef>

#include "catenae/feeding.h"
#include "catenae/gain.h"
#include "catenae/handoff.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 1>;

#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::chain(catenae::gain<float, 1>{0.5f, 0});
#else
constexpr auto k_chain = catenae::gain<float, 1>{0.5f, 0} | lag_t({4, 8});
#endif

using link_t = catenae::handoff<float, 1, 1024, 256, 64>;

std::size_t push_side(const link_t& link, link_t::state& link_state, catenae::feeding_state<decltype(k_chain)>& st,
                      catenae::feeding_workspace<decltype(k_chain)>& ws, catenae::span<const float> in) noexcept;


std::size_t push_side(const link_t& link, link_t::state& link_state, catenae::feeding_state<decltype(k_chain)>& st,
                      catenae::feeding_workspace<decltype(k_chain)>& ws, catenae::span<const float> in) noexcept {
    return catenae::feeding(link, link_state, k_chain, st, ws, in);
}
