// Copyright 2026 Timothy Place
//
// A queue of the caller's own events whose stamp is 16 bits wide, played: such a stamp is right
// for 65,536 frames and then wraps where the frame clock's does not, so play refuses it. Its
// control stamps the event with a std::uint32_t, as the frame clock gives one.
// @relation(CAT-PLAY-005, scope=line)
// Expect: catenae: play times an item by its stamp, a frame of the frame clock's

#include <cstddef>
#include <cstdint>

#include "catenae/play.h"
#include "catenae/queue.h"
#include "catenae/resample.h"

namespace cf {

    using chain_t = decltype(catenae::chain(catenae::up2<float, 1>{}));

    struct event {
        float what;
#ifdef CATENAE_CF_CONTROL
        std::uint32_t stamp;
#else
        std::uint16_t stamp;
#endif
    };

    using queue_t = catenae::queue<event, 8>;

    inline void played(const chain_t& c, catenae::memory_of<chain_t>& m, const float (&in)[64], float (&out)[128],
                       catenae::sources_of<queue_t>& src) {
        catenae::play(c, m, in, out, src, 0u, [](float, std::size_t) noexcept {});
    }

} // namespace cf
