// Copyright 2026 Timothy Place
//
// A control named by a generator's type whose emit has a name: a name hides what its stage
// holds, so the emit answers to its name and to its own type and not to its generator's. The
// name compiles.
// @relation(CAT-NAMED-004, CAT-EMIT-005, scope=line)
// Expect: catenae: a control names no one controlled stage of this chain

#include <vector>

#include "catenae/emit.h"
#include "catenae/named.h"
#include "catenae/unit.h"
#include "catenae_fixtures/controlled.h"

using generator_t = catenae_fixtures::leveled<1>;
struct voice;
constexpr auto k_chain = catenae::chain(catenae::name<voice>(catenae::emit{generator_t{}}));

void call(catenae::memory_of<decltype(k_chain)>& m, catenae::span<const float> in, catenae::span<float> out,
          const std::vector<float>& c) noexcept;


void call(catenae::memory_of<decltype(k_chain)>& m, catenae::span<const float> in, catenae::span<float> out,
          const std::vector<float>& c) noexcept {
#ifdef CATENAE_CF_CONTROL
    static_cast<void>(k_chain.process(m, in, out, catenae::control<voice, catenae::unit::level>(c)));
#else
    static_cast<void>(k_chain.process(m, in, out, catenae::control<generator_t, catenae::unit::level>(c)));
#endif
}
