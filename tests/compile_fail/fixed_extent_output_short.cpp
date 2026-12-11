// Copyright 2026 Timothy Place
//
// A fixed output extent one frame short of what a 1:1 chain writes for its input extent (the
// guide's Stages and chains quotes this message).
// @relation(CAT-CHAIN-015, scope=line)
// Expect: catenae: a fixed output extent holds max_outputs_for of the input extent

#include <array>
#include <cstddef>

#include "catenae/gain.h"

constexpr auto k_chain = catenae::chain(catenae::gain<float, 2>{1.0f, 0});

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t k_out_frames = 64;
#else
constexpr std::size_t k_out_frames = 63;
#endif

void short_out(catenae::memory_of<decltype(k_chain)>& m, const std::array<float, 64 * 2>& in,
               std::array<float, k_out_frames * 2>& out) noexcept;


void short_out(catenae::memory_of<decltype(k_chain)>& m, const std::array<float, 64 * 2>& in,
               std::array<float, k_out_frames * 2>& out) noexcept {
    k_chain.process(m, in, out);
}
