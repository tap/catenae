/// @file slapback.h
/// @brief A slapback whose time a host sets in milliseconds at a rate it learns at run time: the
/// delay line beside the dry pair, its line two seconds long and the caller's, the two summed by a
/// mix (guide: A line the caller owns).
//
// Copyright 2026 Timothy Place
//
// Nothing here is a constant: the rate is the host's, so the chain is made at run time, and so is
// the size of its line. The design is made in float, so an image of it links no software double.

#ifndef CATENAE_EXAMPLES_SLAPBACK_H
#define CATENAE_EXAMPLES_SLAPBACK_H


#include <cmath>
#include <cstdint>

#include "catenae/delay_line.h"
#include "catenae/expected.h"
#include "catenae/gain.h"
#include "catenae/mix.h"
#include "catenae/parallel.h"

namespace example {

    // ANCHOR: types
    /// The delay: a stereo line read by Hermite's cubic, its time in frames and a fraction.
    using slap_line_t = catenae::delay_line<float, 2>;

    /// The dry pair and the wet one side by side, aligned as the caller writes them: the dry arm is
    /// not delayed to meet the wet one, which would undo the slap.
    using slap_pair_t = catenae::parallel<catenae::gain<float, 2>, slap_line_t, catenae::align::by_caller>;

    /// The whole: the stereo input to four channels, the pair, and the four summed to two.
    using slapback_t = catenae::chain<catenae::mix<float, 2, 4>, slap_pair_t, catenae::mix<float, 4, 2>>;
    // ANCHOR_END: types

    // ANCHOR: design
    /// The longest time a host may set, in seconds, which sizes the line.
    inline constexpr double slap_longest_seconds = 2.0;

    /// How long a change of time takes, in seconds: a crossfade from the old read to the new.
    inline constexpr double slap_fade_seconds = 0.01;

    /// The delay's design at `rate` frames a second for `time_ms`, its longest two seconds at that
    /// rate: the time's whole frames and its fraction, or the designer's refusal.
    inline catenae::expected<slap_line_t::design_type, catenae::status> slap_design(double rate,
                                                                                    double time_ms) noexcept {
        const double frames  = time_ms * rate / 1000.0;
        const double longest = std::ceil(slap_longest_seconds * rate);
        if (!(rate > 0.0 && longest <= 4294967295.0 && frames >= 0.0)) {
            return catenae::unexpected(catenae::status::invalid_argument); // no rate, or no time
        }
        if (frames > longest) {
            return catenae::unexpected(catenae::status::out_of_range);
        }
        const double whole = std::floor(frames);
        return slap_line_t::design_type::from_spec(
            catenae::delay_line_spec<float>{}
                .with_frames(static_cast<std::uint32_t>(whole))
                .with_fraction(static_cast<float>(frames - whole))
                .with_longest_frames(static_cast<std::uint32_t>(longest))
                .with_fade_frames(static_cast<std::uint32_t>(std::lround(slap_fade_seconds * rate))));
    }
    // ANCHOR_END: design

    // ANCHOR: make
    /// The slapback at `rate` and `time_ms`, its echo at `wet` beside the dry signal at 1. Each
    /// stage's second argument is the frames a change of it is ramped over: the split and the dry
    /// gain never change, and a new wet level moves over the same 10 ms as a new time.
    inline catenae::expected<slapback_t, catenae::status> slapback(double rate, double time_ms, float wet) noexcept {
        const auto design = slap_design(rate, time_ms);
        if (!design) {
            return catenae::unexpected(design.error());
        }
        const std::uint32_t             ramp = design->fade_frames();
        const catenae::mix<float, 2, 4> split{{1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f}, 0};
        const slap_pair_t               pair{catenae::gain<float, 2>{1.0f, 0}, slap_line_t{*design}};
        const catenae::mix<float, 4, 2> sum{{1.0f, 0.0f, wet, 0.0f, 0.0f, 1.0f, 0.0f, wet}, ramp};
        return split | pair | sum;
    }
    // ANCHOR_END: make

} // namespace example

#endif // CATENAE_EXAMPLES_SLAPBACK_H
