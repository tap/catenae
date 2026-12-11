/// @file channel_strip.h
/// @brief The examples' stereo channel strip: a gain that ramps, a fixed delay, and a halving map.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_EXAMPLES_CHANNEL_STRIP_H
#define CATENAE_EXAMPLES_CHANNEL_STRIP_H


#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/map.h"

namespace example {

    // ANCHOR: channel_strip
    /// Half of what comes in: a fixed gain needs no class, only a map.
    struct halve {
        constexpr float operator()(float x) const noexcept {
            return x * 0.5f;
        }
    };

    // The configuration: a constant. Its type is the topology.
    inline constexpr auto channel_strip =
        catenae::gain<float, 2>{1.0f, 96} | catenae::delay<float, 2, 32>{} | catenae::map<float, 2, halve>{halve{}};
    using channel_strip_t = decltype(channel_strip);
    // ANCHOR_END: channel_strip

    // ANCHOR: proven
    // Proven when the type is formed: every joint is a port<float, 2> meeting a port<float, 2>.
    static_assert(channel_strip_t::is_frame_synchronous, "n frames in, n out, every call");
    static_assert(channel_strip_t::is_in_place, "every stage may write over its input, so the chain may");
    static_assert(channel_strip_t::exact_latency == catenae::ratio{32, 1}, "32 frames, exactly");
    // ANCHOR_END: proven

} // namespace example

#endif // CATENAE_EXAMPLES_CHANNEL_STRIP_H
