/// @file tremolo.h
/// @brief A tremolo: the amplifier of amplifier.h behind a gain, and the chain that makes its level
/// from a tone (guide: Writing a controlled stage).
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_EXAMPLES_TREMOLO_H
#define CATENAE_EXAMPLES_TREMOLO_H

#include <type_traits>

#include "amplifier.h"
#include "catenae/emit.h"
#include "catenae/gain.h"
#include "catenae/offset.h"
#include "catenae/tone.h"

namespace example {

    // ANCHOR: chain
    /// The amplifier behind a gain: its control enters the chain's call by the stage's type and
    /// the unit, and the chain's type publishes it.
    inline constexpr auto tremolo = catenae::gain<float, 2>{0.5f, 0} | amplifier<2>{};

    using tremolo_t  = decltype(tremolo);
    using level_port = catenae::control_port<float, catenae::unit::level>;
    static_assert(std::is_same<catenae::stage_traits<tremolo_t>::controls,
                               catenae::control_list<catenae::control_at<amplifier<2>, level_port>>>::value,
                  "the chain takes the amplifier's level");

    /// What makes the level: a tone of 4 Hz at 48 kHz, half of full scale, raised by a half, so
    /// that the level swings between 0 and 1 about 0.5.
    inline constexpr auto depth =
        catenae::emit{catenae::tone<float, 1>{4.0 / 48000.0, 0.5f}} | catenae::offset<float, 1>{0.5f};
    // ANCHOR_END: chain

} // namespace example

#endif // CATENAE_EXAMPLES_TREMOLO_H
