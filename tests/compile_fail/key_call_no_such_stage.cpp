// Copyright 2026 Timothy Place
//
// A key naming a stage of the chain that takes no key.
// @relation(CAT-CONTROL-014, scope=line)
// Expect: catenae: a key names no one keyed stage of this chain

#include <vector>

#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae_fixtures/keyed.h"

using added_t          = catenae_fixtures::added<float, 1, 1>;
constexpr auto k_chain = catenae::gain<float, 1>{1.0f, 0} | added_t{};

void call(catenae::memory_of<decltype(k_chain)>& m, catenae::span<const float> in, catenae::span<float> out,
          const std::vector<float>& k) noexcept;


void call(catenae::memory_of<decltype(k_chain)>& m, catenae::span<const float> in, catenae::span<float> out,
          const std::vector<float>& k) noexcept {
    static_cast<void>(k);
#ifdef CATENAE_CF_CONTROL
    static_cast<void>(k_chain.process(m, in, out, catenae::key<added_t>(k)));
#else
    static_cast<void>(k_chain.process(m, in, out, catenae::key<catenae::gain<float, 1>>(k)));
#endif
}
