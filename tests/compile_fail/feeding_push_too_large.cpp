// Copyright 2026 Timothy Place
//
// A chain whose chunk is 64 frames feeding a handoff whose largest push is 32: a host's buffer of
// 64 would be pushed whole, and the junction refuses a push above its largest. A largest push of
// 64 compiles.
// @relation(CAT-FEEDING-002, scope=line)
// Expect: catenae: one chunk of the chain writes more frames than the junction's largest push

#include <cstddef>

#include "catenae/feeding.h"
#include "catenae/gain.h"
#include "catenae/handoff.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t k_push = 64;
#else
constexpr std::size_t k_push = 32;
#endif

constexpr auto k_level = catenae::chain(catenae::gain<float, 1>{0.5f, 0});
using link_t           = catenae::handoff<float, 1, 1024, 256, k_push>;
static_assert(decltype(k_level)::chunk == 64, "the chain's chunk");

std::size_t push_side(const link_t& link, link_t::state& link_state, catenae::feeding_state<decltype(k_level)>& st,
                      catenae::feeding_workspace<decltype(k_level)>& ws, catenae::span<const float> in) noexcept;


std::size_t push_side(const link_t& link, link_t::state& link_state, catenae::feeding_state<decltype(k_level)>& st,
                      catenae::feeding_workspace<decltype(k_level)>& ws, catenae::span<const float> in) noexcept {
    return catenae::feeding(link, link_state, k_level, st, ws, in);
}
