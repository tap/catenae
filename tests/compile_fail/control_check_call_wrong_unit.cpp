// Copyright 2026 Timothy Place
//
// The entry's checks alone, asked with a control in a unit its stage does not take: check_call
// refuses the controls process refuses, with the same message.
// @relation(CAT-CHAIN-032, scope=line)
// Expect: catenae: a control's unit is not one its stage takes

#include <array>
#include <cstddef>
#include <vector>

#include "catenae/gain.h"
#include "catenae/unit.h"
#include "catenae_fixtures/controlled.h"

using swept_t          = catenae_fixtures::swept<1>;
constexpr auto k_chain = catenae::gain<float, 1>{1.0f, 0} | swept_t{};

void call(catenae::memory_of<decltype(k_chain)>& m, catenae::span<const float> in, catenae::span<float> out,
          const std::vector<float>& c) noexcept;


void call(catenae::memory_of<decltype(k_chain)>& m, catenae::span<const float> in, catenae::span<float> out,
          const std::vector<float>& c) noexcept {
    static_cast<void>(c);
#ifdef CATENAE_CF_CONTROL
    k_chain.check_call(m.state, in, out, catenae::control<swept_t, catenae::unit::level>(c));
    static_cast<void>(
        k_chain.run_call(m.state, m.workspace, in, out, catenae::control<swept_t, catenae::unit::level>(c)));
#else
    k_chain.check_call(m.state, in, out, catenae::control<swept_t, catenae::unit::phase>(c));
#endif
}
