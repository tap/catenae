/// @file midi_voice.cpp
/// @brief The C ABI's section for notebooks/midi_voice.ipynb: the voice of examples/midi_voice.h
/// played from a MIDI queue, a handler setting its level, and the two chains that make its
/// controls, the note's octaves set on the first.
//
// Copyright 2026 Timothy Place

#include "midi_voice.h"

#include <cstddef>

#include "catenae/chain.h"
#include "catenae/play.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    /// The voice: a saw whose frequency is its first control, its level closed until set, and the
    /// low-pass whose cutoff is its second, each a fraction of Nyquist a frame.
    struct midi_voice {
        using type = example::midi_voice_t;

        static type shipped() noexcept {
            return example::midi_voice;
        }

        /// The level a Note On opens and its Note Off closes, reached over 96 frames.
        static void set_level(type& c, float level) noexcept {
            catenae::apply_design<example::midi_level>(c, catenae::gain_design<float>{level, 96});
        }

        template <typename Sources, typename Handle>
        static std::size_t play(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, Sources& src,
                                std::uint32_t ticks, const Handle& handle, const float* frequency,
                                std::size_t frequency_values, const float* cutoff, std::size_t cutoff_values) noexcept {
            return catenae::play(c, st, ws, in, out, src, ticks, handle,
                                 catenae::control<example::midi_carrier, catenae::unit::frequency>(
                                     catenae::span<const float>(frequency, frequency_values)),
                                 catenae::control<example::lfo_filter_t, catenae::unit::frequency>(
                                     catenae::span<const float>(cutoff, cutoff_values)));
        }
    };

    /// The carrier's frequency from pitch bend on [-1, 1): two semitones each way about the note.
    struct midi_pitch {
        using type = example::midi_pitch_t;

        static type shipped() noexcept {
            return example::midi_pitch;
        }

        /// The note's octaves from Nyquist, which its offset adds.
        static void set_note_octaves(type& c, float octaves) noexcept {
            catenae::apply_design<catenae::offset<float, 1>>(c, catenae::offset_design<float>{octaves});
        }
    };

    /// The cutoff from a controller on [0, 1), 100 Hz to 8 kHz.
    struct midi_brightness {
        using type = example::midi_brightness_t;

        static type shipped() noexcept {
            return example::midi_brightness;
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_MIDI_VOICE)
