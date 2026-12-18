/// @file midi_voice.h
/// @brief A voice played from MIDI on a stereo bus at 48 kHz: a saw whose frequency the note and
/// pitch bend set, its level opened at a Note On and closed at its Note Off, the LFO page's
/// low-pass whose cutoff a controller sets, and the phrase that plays it (guide: A voice from
/// MIDI).
//
// Copyright 2026 Timothy Place
//
// Every design here is a constant, so an image of these chains links no software double, as
// link_gate.MidiImageHasNoSoftwareDouble holds the probe's voice of the same kind to
// (bench/probe/midi_probe.cpp). What a message does is the handler's (midi_voice.cpp): the
// library gives the queue, the parser, the translation and `play`, and no mapping.

#ifndef CATENAE_EXAMPLES_MIDI_VOICE_H
#define CATENAE_EXAMPLES_MIDI_VOICE_H


#include <array>
#include <cstdint>
#include <type_traits>

#include "catenae/convert.h"
#include "catenae/emit.h"
#include "catenae/frame_clock.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/octaves_to_frequency.h"
#include "catenae/offset.h"
#include "catenae/oscillator.h"
#include "lfo_sweep.h"

namespace example {

    /// What the voice finds its stages by.
    struct midi_carrier;
    struct midi_level;

    // ANCHOR: voice
    /// The voice: a saw at half of full scale, its frequency a control, a fraction of Nyquist every
    /// frame; its level, closed until a Note On, a change spread over 96 frames, 2 ms; and the LFO
    /// page's low-pass, its cutoff a control too.
    using midi_carrier_t = catenae::oscillator<float, 2, catenae::oscillator_control::frequency>;
    using midi_level_t   = catenae::gain<float, 2>;

    inline constexpr auto midi_voice =
        catenae::chain(catenae::name<midi_carrier>(catenae::emit{
            midi_carrier_t{catenae::oscillator_design<float>{}.with_frequency(440.0 / 48000.0).with_amplitude(0.5f)}}))
        | catenae::name<midi_level>(midi_level_t{catenae::gain_design<float>{0.0f, 96}}) | lfo_filter;

    /// The voice's own type, which a copy whose designs the handler sets is.
    using midi_voice_t = std::remove_const_t<decltype(midi_voice)>;
    // ANCHOR_END: voice

    // ANCHOR: controls
    /// The carrier's frequency: pitch bend on [-1, 1) times its range, two semitones each way, plus
    /// the note's octaves from Nyquist (A4's, -5.769, until a note sets them), as a fraction of
    /// Nyquist.
    inline constexpr auto midi_pitch = catenae::gain<float, 1>{2.0f / 12.0f, 0} | catenae::offset<float, 1>{-5.7693872f}
                                       | catenae::octaves_to_frequency<float>{};

    /// The cutoff: a controller on [0, 1) across the filter's 6.32 octaves from its lowest,
    /// 100 Hz, -7.907 octaves from Nyquist, to its highest, 8 kHz.
    inline constexpr auto midi_brightness = catenae::gain<float, 1>{6.3219281f, 0}
                                            | catenae::offset<float, 1>{-7.9068904f}
                                            | catenae::octaves_to_frequency<float>{};

    using midi_pitch_t      = std::remove_const_t<decltype(midi_pitch)>;
    using midi_brightness_t = std::remove_const_t<decltype(midi_brightness)>;
    // ANCHOR_END: controls

    // ANCHOR: words
    /// A controller's 32 bits as a q31 word on [0, 1): its top 31.
    constexpr std::int32_t unit_word(std::uint32_t value) noexcept {
        return static_cast<std::int32_t>(value >> 1u);
    }

    /// Pitch bend's 32 bits as a q31 word on [-1, 1): its top bit flipped, so its centre,
    /// 0x80000000, is 0.
    constexpr std::int32_t bend_word(std::uint32_t value) noexcept {
        return static_cast<std::int32_t>(static_cast<std::int64_t>(value) - 2147483648);
    }

    /// A q31 word as a `float`, by `convert`'s rule: one rounding to nearest, and none for a word of
    /// at most 24 significant bits.
    inline float as_float(std::int32_t word) noexcept {
        return catenae::convert<catenae::q31, float, 1>::value(word);
    }
    // ANCHOR_END: words

    // ANCHOR: clock
    /// The frame clock: a counter of 48 MHz, 1000 ticks a frame at 48 kHz, and a packet applied
    /// 64 frames, a callback, after its stamp.
    inline constexpr catenae::frame_clock midi_clock{
        catenae::frame_clock_design::from_spec(catenae::frame_clock_spec{1000u, 1u, 64u}).value()};
    // ANCHOR_END: clock

    /// A byte of MIDI 1.0's stream and the frame its last bit arrives in, at 48 kHz: at 31,250 bits a
    /// second a byte takes 320 us, 15.36 frames, so a message's bytes are 16 frames apart.
    struct midi_byte {
        std::uint32_t frame; ///< when it arrives
        std::uint8_t  value; ///< the byte
    };

    // ANCHOR: phrase
    /// The phrase, 1.25 seconds: the cutoff at 894 Hz, then A3, C4 and E4, each released by a Note
    /// On of velocity 0 in running status, then A4 bent up two semitones and back, its cutoff swept
    /// up, released by a Note Off.
    inline constexpr std::array<midi_byte, 58> midi_phrase = {{
        {400, 0xB0},   {416, 0x4A},   {432, 0x40},   // CC 74, 64: 894 Hz
        {2400, 0x90},  {2416, 0x39},  {2432, 0x64},  // Note On A3, 100
        {11904, 0x39}, {11920, 0x00},                // running status: velocity 0
        {12000, 0x3C}, {12016, 0x64},                // C4
        {21504, 0x3C}, {21520, 0x00},                //
        {21600, 0x40}, {21616, 0x64},                // E4
        {31104, 0x40}, {31120, 0x00},                //
        {31200, 0x45}, {31216, 0x70},                // A4, 112
        {36000, 0xE0}, {36016, 0x00}, {36032, 0x50}, // bend +1/4 of the range
        {37500, 0xE0}, {37516, 0x00}, {37532, 0x60}, // +1/2
        {39000, 0xE0}, {39016, 0x00}, {39032, 0x70}, // +3/4
        {40500, 0xE0}, {40516, 0x7F}, {40532, 0x7F}, // the top: +2 semitones
        {42000, 0xB0}, {42016, 0x4A}, {42032, 0x60}, // CC 74, 96
        {43500, 0x4A}, {43516, 0x7F},                // running status: 127, 8 kHz
        {48000, 0xE0}, {48016, 0x00}, {48032, 0x40}, // the bend's centre
        {48100, 0xB0}, {48116, 0x4A}, {48132, 0x40}, // CC 74, 64
        {51000, 0x80}, {51016, 0x45}, {51032, 0x40}, // Note Off A4
        {51100, 0x90}, {51116, 0x3C}, {51132, 0x50}, // C4 again, 80
        {54000, 0xB0}, {54016, 0x4A}, {54032, 0x20}, // CC 74, 32
        {56000, 0x80}, {56016, 0x3C}, {56032, 0x40}, // Note Off C4
        {57000, 0x90}, {57016, 0x2D}, {57032, 0x64}, // A2
        {59000, 0x2D}, {59016, 0x00},                //
    }};
    // ANCHOR_END: phrase

} // namespace example

#endif // CATENAE_EXAMPLES_MIDI_VOICE_H
