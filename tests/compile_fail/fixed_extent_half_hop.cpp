// Copyright 2026 Timothy Place
//
// A segmented stage of 128 frames given a fixed extent of 64, half its hop.
// @relation(CAT-CHAIN-015, scope=line)
// Expect: a fixed extent must be a whole number of the chain's input groups; wrap the chain in steady

#include <array>

#include "catenae/chain.h"
#include "catenae_fixtures/stages.h"

constexpr auto k_chain = catenae::chain(catenae_fixtures::segmented_stage<1, 128>{});

#ifdef CATENAE_CF_CONTROL
constexpr std::size_t k_frames = 128;
#else
constexpr std::size_t k_frames = 64;
#endif

std::size_t half_hop(catenae::memory_of<decltype(k_chain)>& m, const std::array<float, k_frames>& in,
                     std::array<float, 256>& out) noexcept;


std::size_t half_hop(catenae::memory_of<decltype(k_chain)>& m, const std::array<float, k_frames>& in,
                     std::array<float, 256>& out) noexcept {
    return k_chain.process(m, in, out);
}
