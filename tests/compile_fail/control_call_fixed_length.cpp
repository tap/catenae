// Copyright 2026 Timothy Place
//
// A fixed extent of 64 frames with a fixed control of 32 values.
// @relation(CAT-CHAIN-022, scope=line)
// Expect: catenae: a control's length is the buffer's frames

#include <array>
#include <cstddef>

#include "catenae/gain.h"
#include "catenae/unit.h"
#include "catenae_fixtures/controlled.h"

using swept_t          = catenae_fixtures::swept<1>;
constexpr auto k_chain = catenae::gain<float, 1>{1.0f, 0} | swept_t{};
#ifdef CATENAE_CF_CONTROL
constexpr std::size_t k_values = 64;
#else
constexpr std::size_t k_values = 32;
#endif

void call(catenae::memory_of<decltype(k_chain)>& m, const std::array<float, 64>& in, std::array<float, 64>& out,
          const std::array<float, k_values>& c) noexcept;


void call(catenae::memory_of<decltype(k_chain)>& m, const std::array<float, 64>& in, std::array<float, 64>& out,
          const std::array<float, k_values>& c) noexcept {
    k_chain.process(m, in, out, catenae::control<swept_t, catenae::unit::level>(c));
}
