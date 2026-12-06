// Copyright 2026 Timothy Place
//
// A planar chain of two channels given three of the caller's containers.
// @relation(CAT-CHAIN-019, scope=line)
// Expect: catenae: a planar entry takes one container for each of the port's channels

#include <array>
#include <cstddef>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/interleave.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_given = 2;
#else
    constexpr std::size_t k_given = 3;
#endif
    constexpr auto k_strip =
        catenae::interleave<float, 2>{} | catenae::gain<float, 2>{1.0f, 0} | catenae::deinterleave<float, 2>{};


    inline std::size_t run(catenae::memory_of<decltype(k_strip)>&           m,
                           const std::array<std::array<float, 8>, k_given>& in,
                           std::array<std::array<float, 8>, 2>&             out) noexcept {
        return k_strip.process(m, in, out);
    }

} // namespace cf
