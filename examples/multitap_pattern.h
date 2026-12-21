/// @file multitap_pattern.h
/// @brief A pattern of four taps of one line at a tempo a host sets, each tap's gain and pan a
/// mix after them (guide: Several reads of one line).
//
// Copyright 2026 Timothy Place
//
// The rate and the tempo are the host's, so the chain is made at run time, and its line is the
// caller's, sized from backing_sizes() and bound at the reset. The designs are made in float, so an
// image of them links no software double; the pan's cosine and sine are the host's, between calls.

#ifndef CATENAE_EXAMPLES_MULTITAP_PATTERN_H
#define CATENAE_EXAMPLES_MULTITAP_PATTERN_H


#include <array>
#include <cmath>
#include <cstdint>

#include "catenae/expected.h"
#include "catenae/mix.h"
#include "catenae/multitap.h"

namespace example {

    // ANCHOR: types
    /// Four reads of a mono line, by Hermite's cubic: a frame out is the four taps' frames.
    using pattern_taps_t = catenae::multitap<float, 1, 4>;

    /// Each tap's gain and pan: four channels in, two out, a change ramped.
    using pattern_pan_t = catenae::mix<float, 4, 2>;

    /// The whole: the taps, then their mix to a stereo pair.
    using pattern_t = catenae::chain<pattern_taps_t, pattern_pan_t>;
    // ANCHOR_END: types

    // ANCHOR: pattern
    /// The pattern, in beats: a dotted eighth, a quarter, a dotted quarter and a half note.
    inline constexpr std::array<double, 4> pattern_beats{0.75, 1.0, 1.5, 2.0};

    /// Each tap's level, falling as the pattern goes on.
    inline constexpr std::array<float, 4> pattern_gains{0.7f, 0.5f, 0.35f, 0.25f};

    /// Each tap's place between the two channels, -1 the left and 1 the right.
    inline constexpr std::array<float, 4> pattern_pans{-1.0f, 1.0f, -0.5f, 0.5f};

    /// The slowest tempo a host may set, which sizes the line: two beats at 60 a minute.
    inline constexpr double pattern_slowest_bpm = 60.0;

    /// How long a new tempo takes to reach, in seconds: each tap glides to its time.
    inline constexpr double pattern_glide_seconds = 0.25;

    /// How long a new pan takes, in seconds, ramped by the mix.
    inline constexpr double pattern_pan_seconds = 0.01;
    // ANCHOR_END: pattern

    // ANCHOR: design
    /// The taps' design at `rate` frames a second and `bpm` beats a minute: each tap's time the
    /// frames its beats are at that tempo, its line long enough for the slowest; or the designer's
    /// refusal.
    inline catenae::expected<pattern_taps_t::design_type, catenae::status> pattern_design(double rate,
                                                                                          double bpm) noexcept {
        const double longest = std::ceil(pattern_beats[3] * 60.0 / pattern_slowest_bpm * rate);
        if (!(rate > 0.0 && longest <= 2147483647.0 && bpm >= pattern_slowest_bpm)) {
            return catenae::unexpected(catenae::status::invalid_argument); // no rate, or too slow
        }
        catenae::multitap_spec<float, 4> spec{};
        for (std::size_t t = 0; t < 4; ++t) {
            const double frames = pattern_beats[t] * 60.0 / bpm * rate;
            const double whole  = std::floor(frames);
            spec.taps[t]        = {static_cast<std::uint32_t>(whole), static_cast<float>(frames - whole)};
        }
        return pattern_taps_t::design_type::from_spec(
            spec.with_longest_frames(static_cast<std::uint32_t>(longest))
                .with_glide_frames(static_cast<std::uint32_t>(std::lround(pattern_glide_seconds * rate))));
    }
    // ANCHOR_END: design

    // ANCHOR: pan
    /// The mix's matrix for these gains and places: tap t to the left at g cos(theta) and to the
    /// right at g sin(theta), theta = (1 + p) pi / 4, the equal-power path, so a tap's power is
    /// g^2 wherever it is placed.
    inline pattern_pan_t::matrix_type pattern_matrix(const std::array<float, 4>& gains,
                                                     const std::array<float, 4>& pans) noexcept {
        constexpr float            quarter_pi = 0.785398163397448309616f;
        pattern_pan_t::matrix_type m{};
        for (std::size_t t = 0; t < 4; ++t) {
            const float theta = (1.0f + pans[t]) * quarter_pi;
            m[t]              = gains[t] * std::cos(theta); // row 0, the left
            m[4 + t]          = gains[t] * std::sin(theta); // row 1, the right
        }
        return m;
    }
    // ANCHOR_END: pan

    // ANCHOR: make
    /// The pattern at `rate` and `bpm`, each tap at its gain and place.
    inline catenae::expected<pattern_t, catenae::status> multitap_pattern(double rate, double bpm) noexcept {
        const auto design = pattern_design(rate, bpm);
        if (!design) {
            return catenae::unexpected(design.error());
        }
        const auto ramp = static_cast<std::uint32_t>(std::lround(pattern_pan_seconds * rate));
        return pattern_taps_t{*design} | pattern_pan_t{pattern_matrix(pattern_gains, pattern_pans), ramp};
    }
    // ANCHOR_END: make

} // namespace example

#endif // CATENAE_EXAMPLES_MULTITAP_PATTERN_H
