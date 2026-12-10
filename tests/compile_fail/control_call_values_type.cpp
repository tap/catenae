// Copyright 2026 Timothy Place
//
// A control's values in double, where its port's sample type is float.
// @relation(CAT-CHAIN-022, scope=line)
// Expect: catenae: a control's values are a contiguous container of its port's sample type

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
    const std::vector<double> wide(c.size());
#ifdef CATENAE_CF_CONTROL
    static_cast<void>(k_chain.process(m, in, out, catenae::control<swept_t, catenae::unit::level>(c)));
#else
    static_cast<void>(k_chain.process(m, in, out, catenae::control<swept_t, catenae::unit::level>(wide)));
#endif
}
