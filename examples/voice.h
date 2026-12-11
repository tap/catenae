/// @file voice.h
/// @brief A voice's oscillators on a stereo bus at 48 kHz: a saw whose frequency a sine moves, a
/// saw synced to a sync source, and a saw made at twice the rate and taken down by 2 (guide: A
/// voice).
//
// Copyright 2026 Timothy Place
//
// Every design here is a constant, so its double members are realised at compile time and an
// image of these chains links no software double, as link_gate.OscillatorImageHasNoSoftwareDouble
// holds the probe's voice of the same kind to (bench/probe/oscillator_probe.cpp).

#ifndef CATENAE_EXAMPLES_VOICE_H
#define CATENAE_EXAMPLES_VOICE_H


#include "catenae/emit.h"
#include "catenae/iir_halfband.h"
#include "catenae/named.h"
#include "catenae/offset.h"
#include "catenae/oscillator.h"
#include "catenae/phasor.h"
#include "catenae/resample.h"
#include "catenae/tone.h"

namespace example {

    /// What each chain finds its oscillator by.
    struct carrier;
    struct synced;

    // ANCHOR: fm
    /// FM: a saw at 440 Hz and half of full scale, its frequency a control, a fraction of Nyquist
    /// every frame. Before any control it rests at its design's 440 Hz.
    using carrier_t = catenae::oscillator<float, 2, catenae::oscillator_control::frequency>;

    inline constexpr auto fm_voice = catenae::chain(catenae::name<carrier>(catenae::emit{
        carrier_t{catenae::oscillator_design<float>{}.with_frequency(440.0 / 48000.0).with_amplitude(0.5f)}}));

    /// What moves it: a sine of 110 Hz, a quarter of the carrier, 220 Hz each way about 440 Hz,
    /// each a fraction of Nyquist.
    inline constexpr auto modulator = catenae::emit{catenae::tone<float, 1>{110.0 / 48000.0, 220.0f / 24000.0f}}
                                      | catenae::offset<float, 1>{440.0f / 24000.0f};
    // ANCHOR_END: fm

    // ANCHOR: sync
    /// The sync source: a phasor at 440 Hz, its phase in half-cycles on [-1, 1) a frame.
    inline constexpr auto sync_source = catenae::chain(catenae::emit{catenae::phasor<float>{440.0 / 48000.0}});

    /// The synced oscillator: a saw at 1043 Hz, restarted at its design's phase in the frame where
    /// the source's phase rises through 0, which is 440 times a second.
    using synced_t = catenae::oscillator<float, 2, catenae::oscillator_control::sync>;

    inline constexpr auto synced_voice = catenae::chain(catenae::name<synced>(catenae::emit{
        synced_t{catenae::oscillator_design<float>{}.with_frequency(1043.0 / 48000.0).with_amplitude(0.5f)}}));
    // ANCHOR_END: sync

    // ANCHOR: twice
    /// The saw at 440 Hz made at 96 kHz and taken to 48 kHz by `down2`, for fewer aliases at twice
    /// the frames; and the same into the cheaper recursive half-band, `iir_down2`.
    inline constexpr auto twice =
        catenae::emit{catenae::oscillator<float, 2>{440.0 / 96000.0, 0.5f}} | catenae::down2<float, 2>{};
    inline constexpr auto twice_iir =
        catenae::emit{catenae::oscillator<float, 2>{440.0 / 96000.0, 0.5f}} | catenae::iir_down2<float, 2>{};
    // ANCHOR_END: twice

} // namespace example

#endif // CATENAE_EXAMPLES_VOICE_H
