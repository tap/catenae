// Copyright 2026 Timothy Place
//
// A control given to a chain that takes none.
// @relation(CAT-CHAIN-022, scope=line)
// Expect: catenae: this chain takes no control

#include <array>
#include <cstddef>
#include <vector>

#include "catenae/gain.h"
#include "catenae/unit.h"
#include "catenae_fixtures/controlled.h"

using swept_t          = catenae_fixtures::swept<1>;
constexpr auto k_chain = catenae::chain(catenae::gain<float, 1>{1.0f, 0});

void call(catenae::memory_of<decltype(k_chain)>& m, catenae::span<const float> in, catenae::span<float> out,
          const std::vector<float>& c) noexcept;


void call(catenae::memory_of<decltype(k_chain)>& m, catenae::span<const float> in, catenae::span<float> out,
          const std::vector<float>& c) noexcept {
    static_cast<void>(c);
#ifdef CATENAE_CF_CONTROL
    static_cast<void>(k_chain.process(m, in, out));
#else
    static_cast<void>(k_chain.process(m, in, out, catenae::control<swept_t, catenae::unit::level>(c)));
#endif
}
