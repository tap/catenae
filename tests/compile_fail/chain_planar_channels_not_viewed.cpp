// Copyright 2026 Timothy Place
//
// A planar chain given channels no span of its values views: a float chain's channels in double.
// @relation(CAT-CHAIN-019, scope=line)
// Expect: catenae: a planar entry's channels are each a container a span of the port's values views

#include <array>
#include <cstddef>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/interleave.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using channel = std::array<float, 8>;
#else
    using channel = std::array<double, 8>;
#endif
    constexpr auto k_strip =
        catenae::interleave<float, 2>{} | catenae::gain<float, 2>{1.0f, 0} | catenae::deinterleave<float, 2>{};


    inline std::size_t run(catenae::memory_of<decltype(k_strip)>& m, const std::array<channel, 2>& in,
                           std::array<std::array<float, 8>, 2>& out) noexcept {
        return k_strip.process(m, in, out);
    }

} // namespace cf
