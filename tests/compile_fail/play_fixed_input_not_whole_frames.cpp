// Copyright 2026 Timothy Place
//
// A buffer of fixed extent in and out, played from a queue, whose input is 127 values of a
// stereo chain, half a frame short of 64 frames: play checks a fixed extent by the compiler, as
// the chain's fixed entry does. Its control gives the input its 128 values.
// @relation(CAT-PLAY-002, scope=line)
// Expect: catenae: a fixed input extent is a whole number of frames

#include <cstddef>
#include <cstdint>

#include "catenae/delay.h"
#include "catenae/play.h"

namespace cf {

    using chain_t = decltype(catenae::chain(catenae::delay<float, 2, 3>{}));
#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_values = 128;
#else
    constexpr std::size_t k_values = 127;
#endif

    inline void played(const chain_t& c, catenae::memory_of<chain_t>& m, const float (&in)[k_values], float (&out)[128],
                       catenae::sources<8>& src) {
        catenae::play(c, m, in, out, src, 0u, [](const catenae::packet&, std::size_t) noexcept {});
    }

} // namespace cf
