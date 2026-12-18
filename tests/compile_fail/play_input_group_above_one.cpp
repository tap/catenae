// Copyright 2026 Timothy Place
//
// A chain ending in down2, which takes its input two frames at a time, played from a queue: play
// cuts a call at a packet's frame, which such a chain cannot take. Its control plays up2, whose
// input group is 1.
// @relation(CAT-PLAY-007, scope=line)
// Expect: catenae: play cuts a call at an item's frame, so its chain takes any count of frames

#include <cstddef>
#include <cstdint>

#include "catenae/play.h"
#include "catenae/resample.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using chain_t = decltype(catenae::chain(catenae::up2<float, 1>{}));
#else
    using chain_t = decltype(catenae::chain(catenae::down2<float, 1>{}));
#endif

    inline void played(const chain_t& c, catenae::memory_of<chain_t>& m, const float (&in)[64], float (&out)[128],
                       catenae::sources<8>& src) {
        catenae::play(c, m, in, out, src, 0u, [](const catenae::packet&, std::size_t) noexcept {});
    }

} // namespace cf
