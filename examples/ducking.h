/// @file ducking.h
/// @brief A voice-over ducking music: a microphone's voice, its rumble cut, de-essed and held under
/// a ceiling, is the key of a compressor on the stereo music, which falls while the voice speaks
/// and rises in its pauses (guide: Ducking and de-essing).
//
// Copyright 2026 Timothy Place
//
// The duck's design was printed in hexadecimal, so that every bit is written, by from_spec() on the
// hosted Linux leg's build (GCC 13, glibc's exp and expm1), from the spec beside it; the battery
// checks it against from_spec() on every leg (test_detect.cpp, TheDucksTableIsWhatFromSpecGives).
// The other designs are leveling_tables.h's and dynamics_tables.h's. Nothing here runs a designer:
// an image of these tables links no software double. The times are in frames: at 48 kHz, 48
// frames is 1 ms.

#ifndef CATENAE_EXAMPLES_DUCKING_H
#define CATENAE_EXAMPLES_DUCKING_H


#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/compressor.h"
#include "catenae/delay.h"
#include "catenae/detect.h"
#include "catenae/dynamics_design.h"
#include "catenae/limiter.h"
#include "catenae/ratio.h"
#include "dynamics_tables.h"
#include "leveling_tables.h"

namespace example {

    // ANCHOR: voice
    /// The voice's ceiling looks this many frames ahead, and so the voice leaves this late.
    inline constexpr std::size_t voice_lookahead = 48;

    /// The de-esser of dynamics_tables.h, mono: it detects its input through a high-pass at 5 kHz,
    /// and the voice passes no filter.
    using voice_deesser_t = catenae::compressor<float, 1, catenae::detect::input<catenae::biquad<float, 1>>>;

    /// The voice: its rumble cut at 80 Hz, de-essed, and no sample past -1 dB.
    inline constexpr auto voice_path = catenae::biquad<float, 1, 1>{low_cut}
                                       | voice_deesser_t{deesser_design, catenae::biquad<float, 1>{deesser_highpass}}
                                       | catenae::limiter<float, 1, voice_lookahead>{ceiling_design};
    using voice_path_t = decltype(voice_path);
    // ANCHOR_END: voice

    // ANCHOR: duck
    /// from_spec({-40 dB, ratio 8, a 6 dB knee, attack 480, release 14400, make-up 0}): a voice above
    /// -40 dB pulls the music down within some 30 ms, and the music returns over some 300 ms.
    inline constexpr auto duck_design = catenae::compressor_design<float>::from_table(
        {-0x1.26bb1cp+2f, 0x1.61ad54p-2f, 0x1.cp-1f, 0x1.4445f2p-1f, 0x0p+0f, 0x1.feef38p-1f, 0x1.10c84cp-9f,
         0x1.fff6e6p-1f, 0x1.2342dp-14f});

    /// The ducker: a compressor on the stereo music whose level is its key's, one channel.
    using ducker_t = catenae::compressor<float, 2, catenae::detect::key<1>>;

    /// The music: delayed as the voice is, so that the voice keys the music it is heard with, then
    /// ducked.
    inline constexpr auto music_bus = catenae::delay<float, 2, voice_lookahead>{} | ducker_t{duck_design};
    using music_bus_t               = decltype(music_bus);

    static_assert(music_bus_t::rate_ratio == catenae::ratio{1, 1});
    static_assert(music_bus_t::exact_latency == catenae::ratio{voice_lookahead, 1});
    // ANCHOR_END: duck

} // namespace example

#endif // CATENAE_EXAMPLES_DUCKING_H
