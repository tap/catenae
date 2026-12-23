// Copyright 2026 Timothy Place
//
// A part of a checked call, run with a control in a unit its stage does not take: run_call takes
// each control as process takes it, and refuses the controls process refuses, with the same
// message.
// @relation(CAT-CHAIN-033, scope=line)
// Expect: catenae: a control's unit is not one its stage takes

#include <array>
#include <cstddef>
#include <vector>

#include "catenae/gain.h"
#include "catenae/unit.h"
#include "catenae_fixtures/controlled.h"

using swept_t          = catenae_fixtures::swept<1>;
constexpr auto k_chain = catenae::gain<float, 1>{1.0f, 0} | swept_t{};

std::size_t part(catenae::memory_of<decltype(k_chain)>& m, catenae::span<const float> in, catenae::span<float> out,
                 const std::vector<float>& c) noexcept;


std::size_t part(catenae::memory_of<decltype(k_chain)>& m, catenae::span<const float> in, catenae::span<float> out,
                 const std::vector<float>& c) noexcept {
#ifdef CATENAE_CF_CONTROL
    return k_chain.run_call(m.state, m.workspace, in, out, catenae::control<swept_t, catenae::unit::level>(c));
#else
    return k_chain.run_call(m.state, m.workspace, in, out, catenae::control<swept_t, catenae::unit::phase>(c));
#endif
}
