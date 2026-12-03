// Copyright 2026 Timothy Place and the catenae contributors
// A pull side for requests of up to 256 frames behind an asynchronous converter fed 64 at a time
// whose target is 300: it needs 256 + 64 + 8 (catenae/async.h's rule), so the pull side does not
// compile; 328 does.
// Verifies CAT-ASYNC-003.
// Expect: catenae: the junction does not serve this pull side
#include <cstddef>

#include "catenae/async.h"
#include "catenae/fed_by.h"
#include "catenae/gain.h"

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t k_target = 328;
#else
constexpr std::size_t k_target = 300;
#endif

constexpr auto k_level = catenae::chain(catenae::gain<float, 1>{0.5f, 0});
using link_t           = catenae::async<float, 1, 2048, k_target, 64>;

std::size_t pull_side(const link_t& link, link_t::state& link_state, catenae::fed_by_state<decltype(k_level)>& st,
                      catenae::fed_by_workspace<decltype(k_level), 256>& ws, catenae::span<float> out) noexcept;
std::size_t pull_side(const link_t& link, link_t::state& link_state, catenae::fed_by_state<decltype(k_level)>& st,
                      catenae::fed_by_workspace<decltype(k_level), 256>& ws, catenae::span<float> out) noexcept {
    return catenae::fed_by(link, link_state, k_level, st, ws, out);
}
