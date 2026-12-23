// Copyright 2026 Timothy Place
//
// A buffer of fixed extent in and out, played from a queue, whose output is two values short of
// the 128 that up2 writes for 64 frames: play checks a fixed extent by the compiler, as the
// chain's fixed entry does. Its control gives the output its 128 values.
// @relation(CAT-PLAY-002, scope=line)
// Expect: catenae: a fixed output extent holds max_outputs_for of the input extent

#include <cstddef>
#include <cstdint>

#include "catenae/play.h"
#include "catenae/resample.h"

namespace cf {

    using chain_t = decltype(catenae::chain(catenae::up2<float, 1>{}));
#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_values = 128;
#else
    constexpr std::size_t k_values = 126;
#endif

    inline void played(const chain_t& c, catenae::memory_of<chain_t>& m, const float (&in)[64], float (&out)[k_values],
                       catenae::sources<8>& src) {
        catenae::play(c, m, in, out, src, 0u, [](const catenae::packet&, std::size_t) noexcept {});
    }

} // namespace cf
