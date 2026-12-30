/// @file third_octaves.h
/// @brief A real-time analyzer: a stereo bus's level in each of the 31 third-octave bands from 20 Hz
/// to 20 kHz, a band meter in a tap, at 48 kHz from tables in ROM or at a rate learnt at run time
/// (guide: A real-time analyzer).
//
// Copyright 2026 Timothy Place
//
// The bank's words are a table generator's (third_octaves_tables.h). The two weightings' coefficients
// are band_meter_design's coefficient_of(), printed in hexadecimal, and the battery checks them
// against it on every leg, within a float ulp where another maths library rounds otherwise
// (test_band_meter.cpp). So an image of the constant analyzer runs no designer.

#ifndef CATENAE_EXAMPLES_THIRD_OCTAVES_H
#define CATENAE_EXAMPLES_THIRD_OCTAVES_H

#include <array>
#include <type_traits>

#include "catenae/band_meter.h"
#include "catenae/bands.h"
#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/tap.h"
#include "third_octaves_tables.h"

namespace example {

    // ANCHOR: analyzer
    /// 31 bands of three sections each on two channels: a level a band a channel, every 480 frames.
    using third_octaves_t = catenae::band_meter<float, 2, 31, 3>;

    /// The time weightings F and S at 48 kHz, 6,000 and 48,000 frames: what a level moves toward each
    /// frame's square by.
    inline constexpr float fast_48k = 0x1.5d7f08p-13f;
    inline constexpr float slow_48k = 0x1.5d858ep-16f;

    /// The meter in a tap, F to begin with: the audio passes unchanged, and the bands' words stay in
    /// their table.
    inline constexpr auto analyzer = catenae::chain(
        catenae::tap{third_octaves_t{third_octaves_t::design_type::from_table(third_octaves_design, fast_48k)}});

    using analyzer_t = std::remove_const_t<decltype(analyzer)>;
    // ANCHOR_END: analyzer

    // ANCHOR: weighting
    /// F or S from the next frame, set between two calls: the bands' design stays as it is and the
    /// levels go on from where they stand.
    inline void set_weighting(analyzer_t& on, float coefficient) noexcept {
        const auto& bands = catenae::stage<third_octaves_t>(on).design().bank();
        catenae::apply_design<third_octaves_t>(on, third_octaves_t::design_type::from_table(bands, coefficient));
    }
    // ANCHOR_END: weighting

    // ANCHOR: rate
    /// The bands' centres in hertz, which no rate changes.
    inline constexpr auto third_octave_centres = *catenae::standard_bands<31>(20.0f, 20000.0f);

    /// The words of the 93 sections, which an analyzer made at run time views and its host keeps.
    using band_words = std::array<third_octaves_t::section_type, 31 * 3>;

    /// The same analyzer at a rate learnt at run time, F to begin with, its words written into `words`,
    /// which no analyzer still running may view; or why there is none at that rate, `words` as it was.
    inline catenae::expected<analyzer_t, catenae::status> analyzer_at(float rate, band_words& words) noexcept {
        const auto centres = catenae::at_rate<float>(third_octave_centres, rate);
        if (!centres) {
            return catenae::unexpected(centres.error());
        }
        const auto meter = third_octaves_t::from_spec({{*centres}, catenae::time_weighting_fast<float>(rate)}, words);
        if (!meter) {
            return catenae::unexpected(meter.error());
        }
        return catenae::chain(catenae::tap{*meter});
    }
    // ANCHOR_END: rate

} // namespace example

#endif // CATENAE_EXAMPLES_THIRD_OCTAVES_H
