// Copyright 2026 Timothy Place
//
// A call that gives one stage's control and not the other's: every control is given.
// @relation(CAT-CHAIN-022, scope=line)
// Expect: catenae: a stage of this chain takes a control the call does not give

#include <array>
#include <cstddef>
#include <vector>

#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/unit.h"
#include "catenae_fixtures/controlled.h"

using swept_t = catenae_fixtures::swept<1>;
struct second;
constexpr auto k_chain = swept_t{} | catenae::named<second, swept_t>{};

void call(catenae::memory_of<decltype(k_chain)>& m, catenae::span<const float> in, catenae::span<float> out,
          const std::vector<float>& c) noexcept;


void call(catenae::memory_of<decltype(k_chain)>& m, catenae::span<const float> in, catenae::span<float> out,
          const std::vector<float>& c) noexcept {
    static_cast<void>(c);
#ifdef CATENAE_CF_CONTROL
    static_cast<void>(k_chain.process(m, in, out, catenae::control<swept_t, catenae::unit::level>(c),
                                      catenae::control<second, catenae::unit::level>(c)));
#else
    static_cast<void>(k_chain.process(m, in, out, catenae::control<swept_t, catenae::unit::level>(c)));
#endif
}
