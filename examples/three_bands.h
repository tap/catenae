/// @file three_bands.h
/// @brief A stereo bus in three bands, a level a band and a dry gain beside each inside the band, its
/// crossovers moved by a host between calls (guide: Splitting into bands).
//
// Copyright 2026 Timothy Place
//
// The stage in each band is a gain, so that what comes out can be worked out by hand. Any stereo
// stage in `float` stands in its place that gives one frame out for each in, takes no key and no
// control, and has a latency that is exact and a whole count of frames. The crossover starts from a
// table in ROM (three_bands_tables.h), so the bus is a constant.

#ifndef CATENAE_EXAMPLES_THREE_BANDS_H
#define CATENAE_EXAMPLES_THREE_BANDS_H

#include <cstdint>
#include <type_traits>

#include "catenae/crossover.h"
#include "catenae/frequency.h"
#include "catenae/gain.h"
#include "catenae/mix.h"
#include "catenae/multiband.h"
#include "catenae/named.h"
#include "catenae/parallel.h"
#include "three_bands_tables.h"

namespace example {

    /// The frames a new level, a new blend and a new pair of crossovers each take: 10 ms at 48 kHz.
    inline constexpr std::uint32_t band_ramp_frames = 480;

    // ANCHOR: band
    /// Two stereo pairs, a dry and a wet, summed to one.
    using band_blend_t = catenae::mix<float, 4, 2>;

    /// The blend that is `dry` of the dry pair and the rest of the wet, reached over the example's ramp.
    constexpr band_blend_t::design_type band_blend(float dry) noexcept {
        const float wet = 1.0f - dry;
        return {{dry, 0.0f, wet, 0.0f, 0.0f, dry, 0.0f, wet}, band_ramp_frames};
    }

    /// A stage beside its own band's dry signal: the band copied to four channels, a dry gain on the
    /// first two and the stage on the others, and the two pairs blended back to one. Both have been
    /// through the same crossovers, so they are in phase; `parallel` holds the dry pair back by the
    /// stage's latency.
    template <typename Stage>
    constexpr auto with_dry(const Stage& stage) noexcept {
        return catenae::mix<float, 2, 4>{{1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f}, 0}
               | catenae::parallel{catenae::gain<float, 2>{1.0f, 0}, stage} | band_blend_t{band_blend(0.0f)};
    }
    // ANCHOR_END: band

    // ANCHOR: bands
    struct split; // the crossover's name, and each band's
    struct low;
    struct mid;
    struct high;

    using split_t = catenae::crossover<float, 2, 3>;
    using level_t = catenae::gain<float, 2>;
    using band_t  = decltype(with_dry(level_t{1.0f, 0}));

    /// The bus: three bands that cross at 250 Hz and 4 kHz, the lowest at half its level and the
    /// highest at twice, no dry signal in any.
    inline constexpr auto three_bands =
        catenae::multiband_of(catenae::name<split>(split_t{three_bands_ramped}),
                              catenae::name<low>(with_dry(level_t{0.5f, band_ramp_frames})),
                              catenae::name<mid>(with_dry(level_t{1.0f, band_ramp_frames})),
                              catenae::name<high>(with_dry(level_t{2.0f, band_ramp_frames})));

    using three_bands_t = std::remove_const_t<decltype(three_bands)>;
    // ANCHOR_END: bands

    // ANCHOR: host
    /// What a host does between two calls, one thread making the design and setting it; a control thread
    /// makes it and posts it through a mailbox for the audio thread to set. The crossovers are the
    /// chain's own stage, one hop away: a new pair, in hertz at 48 kHz, is moved to over `ramp_frames`.
    /// False where the designer refuses it, and the bus runs on as it was.
    inline bool set_crossovers(three_bands_t& bus, float lower_hz, float upper_hz,
                               std::uint32_t ramp_frames = band_ramp_frames) noexcept {
        const auto design = split_t::design_type::from_spec(
            {{catenae::cycles_per_sample(lower_hz, 48000), catenae::cycles_per_sample(upper_hz, 48000)}}, ramp_frames);
        if (design) {
            catenae::apply_design<split>(bus, *design);
        }
        return design.has_value();
    }

    /// A band is two hops away: the chain's stage 1 holds the bands, and there its name finds it.
    template <typename Band>
    band_t& band(three_bands_t& bus) noexcept {
        return catenae::stage<Band>(catenae::stage<1>(bus));
    }

    /// A band's level, its stage's design.
    inline void set_level(band_t& of, float level) noexcept {
        of.stage<1>().arm<1>().set_design({level, band_ramp_frames});
    }

    /// A band's dry signal, from 0, none, to 1, which bypasses the band.
    inline void set_dry(band_t& of, float dry) noexcept {
        of.stage<band_blend_t>().set_design(band_blend(dry));
    }
    // ANCHOR_END: host

} // namespace example

#endif // CATENAE_EXAMPLES_THREE_BANDS_H
