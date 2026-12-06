// Copyright 2026 Timothy Place
//
// A flush into three of the caller's containers through a chain whose planar output has two
// channels.
// @relation(CAT-CHAIN-019, scope=line)
// Expect: catenae: a planar entry takes one container for each of the port's channels

#include <array>
#include <cstddef>

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/interleave.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_given = 2;
#else
    constexpr std::size_t k_given = 3;
#endif
    constexpr auto k_strip = catenae::delay<float, 2, 32>{} | catenae::deinterleave<float, 2>{};


    inline std::size_t end(catenae::memory_of<decltype(k_strip)>&      m,
                           std::array<std::array<float, 64>, k_given>& out) noexcept {
        return k_strip.flush(m, out);
    }

} // namespace cf
