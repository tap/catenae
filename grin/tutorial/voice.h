// Copyright 2026 Timothy Place
#ifndef GRIN_TUTORIAL_VOICE_H
#define GRIN_TUTORIAL_VOICE_H

#include "grin/space.h"

namespace synth {
    // ANCHOR: catalogue
    inline constexpr auto editable = grin::access::read | grin::access::write | grin::access::observe;
    inline constexpr auto voice    = grin::group("synth", grin::leaf("gain", "f", grin::operation::parameter, editable),
                                                 grin::leaf("pitch", "f", grin::operation::parameter, editable));
    inline constexpr grin::declared<voice> published{};
    // ANCHOR_END: catalogue

    // ANCHOR: parameters
    inline constexpr std::array controls{grin::parameter{published.nodes[0].path, grin::unit::linear, 0.F, 1.F, 1.F,
                                                         grin::range_policy::reject, voice.entries[0].writable},
                                         grin::parameter{published.nodes[1].path, grin::unit::hertz, 20.F, 20000.F,
                                                         440.F, grin::range_policy::reject, voice.entries[1].writable}};
    // ANCHOR_END: parameters
} // namespace synth

#endif
