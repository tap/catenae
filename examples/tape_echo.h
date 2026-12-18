/// @file tape_echo.h
/// @brief A tape-loop echo whose time a host turns as a knob, its repeats darkened by a low-pass
/// in the loop and their pitch bent by each turn; and beside it a chorus and a flanger, an LFO's
/// chain making each one's time every frame (guide: A tape-loop echo).
//
// Copyright 2026 Timothy Place
//
// The rate is 48 kHz. The designs are made by the stages' own from_spec() in float, at run time:
// an image of them links no software double. The LFOs are constants.

#ifndef CATENAE_EXAMPLES_TAPE_ECHO_H
#define CATENAE_EXAMPLES_TAPE_ECHO_H


#include <cmath>
#include <cstdint>

#include "catenae/dc_blocker.h"
#include "catenae/emit.h"
#include "catenae/expected.h"
#include "catenae/feedback_delay.h"
#include "catenae/gain.h"
#include "catenae/offset.h"
#include "catenae/svf.h"
#include "catenae/tone.h"

namespace example {

    /// The rate everything here runs at, in frames a second.
    inline constexpr double echo_rate = 48000.0;

    // ANCHOR: tape_types
    /// The loop's low-pass: one section of the state-variable filter, stereo.
    using tape_tone_t = catenae::svf<float, 2, 1>;

    /// The echo: a stereo line read by Hermite's cubic, its repeats returning through the low-pass.
    using tape_echo_t = catenae::feedback_delay<float, 2, catenae::delay_read::hermite, tape_tone_t>;
    // ANCHOR_END: tape_types

    // ANCHOR: tape_design
    /// The longest time the knob reaches, in seconds, which sizes the line.
    inline constexpr double tape_longest_seconds = 2.0;

    /// How long the tape takes to reach a new time, in seconds: the knob's inertia. A glide of
    /// G frames never reads backward while it lengthens the time by at most G / 2.443 frames, here
    /// 9,823 frames, 205 ms.
    inline constexpr double tape_glide_seconds = 0.5;

    /// The echo's design for the knob at `time_ms`, its repeats at `feedback` and the mix at
    /// `mix`, 0 dry to 1 the repeats alone: or the designer's refusal.
    inline catenae::expected<tape_echo_t::design_type, catenae::status> tape_design(double time_ms, float feedback,
                                                                                    float mix) noexcept {
        const double frames = time_ms * echo_rate / 1000.0;
        if (!(frames >= 0.0)) {
            return catenae::unexpected(catenae::status::invalid_argument); // not a time
        }
        if (frames > tape_longest_seconds * echo_rate) {
            return catenae::unexpected(catenae::status::out_of_range);
        }
        const double whole = std::floor(frames);
        return tape_echo_t::design_type::from_spec(
            catenae::feedback_delay_spec<float>{}
                .with_frames(static_cast<std::uint32_t>(whole))
                .with_fraction(static_cast<float>(frames - whole))
                .with_longest_frames(static_cast<std::uint32_t>(tape_longest_seconds * echo_rate))
                .with_glide_frames(static_cast<std::uint32_t>(tape_glide_seconds * echo_rate))
                .with_feedback(feedback)
                .with_mix(mix)
                .with_ramp_frames(480));
    }
    // ANCHOR_END: tape_design

    // ANCHOR: tape_make
    /// The echo as a chain of one: the knob at `time_ms`, and the repeats through a low-pass at
    /// 3 kHz, so that each is darker than the one before.
    inline catenae::expected<catenae::chain<tape_echo_t>, catenae::status> tape_echo(double time_ms, float feedback,
                                                                                     float mix) noexcept {
        const auto design = tape_design(time_ms, feedback, mix);
        if (!design) {
            return catenae::unexpected(design.error());
        }
        const auto tone = tape_tone_t::design_type::from_spec(catenae::svf_spec<float>{}
                                                                  .with_response(catenae::svf_response::lowpass)
                                                                  .with_frequency(3000.0f / 48000.0f)
                                                                  .with_q(0.7071f));
        if (!tone) {
            return catenae::unexpected(tone.error());
        }
        return catenae::chain(tape_echo_t{*design, tape_tone_t{*tone}});
    }
    // ANCHOR_END: tape_make

    // ANCHOR: chorus
    /// The chorus: the time a control, a frame each; no feedback, so the loop stage is the default.
    using chorus_t = catenae::feedback_delay<float, 2, catenae::delay_read::hermite, catenae::dc_blocker<float, 2>, 32,
                                             catenae::feedback_delay_control::frames>;

    /// Its LFO: a tone of 0.8 Hz swinging 96 frames, 2 ms, either side of 960, 20 ms.
    inline constexpr auto chorus_lfo = catenae::emit{catenae::tone<float, 1>{0.8 / echo_rate, 1.0f}}
                                       | catenae::gain<float, 1>{96.0f, 0} | catenae::offset<float, 1>{960.0f};

    /// The chorus at an equal mix. A controlled stage reads neither its design's time nor its
    /// glide: the time stands for the range's middle, and the control is held to the least time,
    /// 33 frames, and the longest, 1,152.
    inline catenae::expected<chorus_t, catenae::status> chorus() noexcept {
        return chorus_t::from_spec(catenae::feedback_delay_spec<float>{}
                                       .with_frames(960)
                                       .with_longest_frames(1152)
                                       .with_feedback(0.0f)
                                       .with_mix(0.5f));
    }
    // ANCHOR_END: chorus

    // ANCHOR: flanger
    /// The flanger: a chunk of 8, so its least time is 9 frames, a fifth of a millisecond.
    using flanger_t = catenae::feedback_delay<float, 2, catenae::delay_read::hermite, catenae::dc_blocker<float, 2>, 8,
                                              catenae::feedback_delay_control::frames>;

    /// Its LFO: a tone of 0.2 Hz between 24 frames and 240, 0.5 ms and 5 ms.
    inline constexpr auto flanger_lfo = catenae::emit{catenae::tone<float, 1>{0.2 / echo_rate, 1.0f}}
                                        | catenae::gain<float, 1>{108.0f, 0} | catenae::offset<float, 1>{132.0f};

    /// The flanger at an equal mix, its repeats at 0.7 through the DC blocker.
    inline catenae::expected<flanger_t, catenae::status> flanger() noexcept {
        return flanger_t::from_spec(catenae::feedback_delay_spec<float>{}
                                        .with_frames(132)
                                        .with_longest_frames(256)
                                        .with_feedback(0.7f)
                                        .with_mix(0.5f));
    }
    // ANCHOR_END: flanger

} // namespace example

#endif // CATENAE_EXAMPLES_TAPE_ECHO_H
