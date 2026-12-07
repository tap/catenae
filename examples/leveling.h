/// @file leveling.h
/// @brief Two strips that level: a microphone's, high-passed, leveled and held under a ceiling,
/// and a stereo programme's, leveled by its loudness and held under the same ceiling (guide:
/// Leveling).
//
// Copyright 2026 Timothy Place
//
// The designs are tables: the levelers' and the high-pass's in leveling_tables.h, the K-weighting
// in loudness.h and the limiter's ceiling in dynamics_tables.h. Nothing here runs a designer.

#ifndef CATENAE_EXAMPLES_LEVELING_H
#define CATENAE_EXAMPLES_LEVELING_H


#include "catenae/agc.h"
#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/limiter.h"
#include "catenae/ratio.h"
#include "dynamics_tables.h"
#include "leveling_tables.h"
#include "loudness.h"

namespace example {

    // ANCHOR: microphone_strip
    /// The microphone: its rumble out of the audio, its level brought toward -20 dB, and no sample
    /// past the ceiling of -1 dB. The leveler is unweighted: it hears what leaves the high-pass.
    using microphone_agc_t = catenae::agc<float, 1>;

    inline constexpr auto microphone_strip = catenae::biquad<float, 1, 1>{low_cut} | microphone_agc_t{microphone_design}
                                             | catenae::limiter<float, 1, 48>{ceiling_design};
    using microphone_strip_t = decltype(microphone_strip);
    // ANCHOR_END: microphone_strip

    // ANCHOR: programme_strip
    /// The programme: its level K-weighted, so it is a loudness, brought toward -23 LUFS, then the
    /// same ceiling. The K-weighting runs over the leveler's copy of the input and nowhere else:
    /// what leaves is the programme times one gain.
    using programme_agc_t = catenae::agc<float, 2, catenae::biquad<float, 2, 2>>;

    inline constexpr auto programme_strip =
        programme_agc_t{programme_design, catenae::biquad<float, 2, 2>{k_weighting_48k}}
        | catenae::limiter<float, 2, 48>{ceiling_design};
    using programme_strip_t = decltype(programme_strip);

    static_assert(programme_strip_t::exact_latency == catenae::ratio{48, 1}); // the weighting delays no audio
    // ANCHOR_END: programme_strip

} // namespace example

#endif // CATENAE_EXAMPLES_LEVELING_H
