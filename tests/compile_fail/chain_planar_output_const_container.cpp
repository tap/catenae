// Copyright 2026 Timothy Place
//
// A planar chain given its output channels in const containers: nothing is written through one,
// so no span of the port's values views it. A const array of views is taken; this is the same
// array of containers.
// @relation(CAT-CHAIN-019, scope=line)
// Expect: catenae: a planar entry's channels are each a container a span of the port's values views

#include <array>
#include <cstddef>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/interleave.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using output = std::array<std::array<float, 8>, 2>;
#else
    using output = const std::array<std::array<float, 8>, 2>;
#endif
    constexpr auto k_strip =
        catenae::interleave<float, 2>{} | catenae::gain<float, 2>{1.0f, 0} | catenae::deinterleave<float, 2>{};


    inline std::size_t run(catenae::memory_of<decltype(k_strip)>& m, const std::array<std::array<float, 8>, 2>& in,
                           output& out) noexcept {
        return k_strip.process(m, in, out);
    }

} // namespace cf
