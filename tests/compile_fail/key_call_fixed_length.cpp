// Copyright 2026 Timothy Place
//
// A fixed extent of 64 frames with a fixed stereo key of 64 values: a key holds its channels'
// values a frame, 128.
// @relation(CAT-CONTROL-014, scope=line)
// Expect: catenae: a key's length is the buffer's frames times its channels

#include <array>
#include <cstddef>

#include "catenae/gain.h"
#include "catenae_fixtures/keyed.h"

using added_t          = catenae_fixtures::added<float, 1, 2>;
constexpr auto k_chain = catenae::gain<float, 1>{1.0f, 0} | added_t{};
#ifdef CATENAE_CF_CONTROL
constexpr std::size_t k_values = 128;
#else
constexpr std::size_t k_values = 64;
#endif

void call(catenae::memory_of<decltype(k_chain)>& m, const std::array<float, 64>& in, std::array<float, 64>& out,
          const std::array<float, k_values>& k) noexcept;


void call(catenae::memory_of<decltype(k_chain)>& m, const std::array<float, 64>& in, std::array<float, 64>& out,
          const std::array<float, k_values>& k) noexcept {
    k_chain.process(m, in, out, catenae::key<added_t>(k));
}
