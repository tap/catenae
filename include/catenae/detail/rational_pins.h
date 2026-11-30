/// @file rational_pins.h
/// @brief The pinned taps per branch of each profile's Nyquist designs, by band and design
/// divisor: the one home of the numbers the library's designs and the table generator read.
// Copyright 2026 Timothy Place and the catenae contributors
//
// SampleRateTap's relaxation tables (rational/include/tap/sr/rational/design.h at 4496888,
// k_super_economy_relaxations to k_transparent_relaxations; NOTICE.md), the rows of the design
// divisors within a family: m for the bands 2, 3, 4, 6, 8 of a stage whose passband is the
// profile's over the divisor times its own lower rate, the smallest m whose design (Kaiser's beta
// for A + 4 dB) meets the stopband A with 1 dB to spare on a 16384-point grid. The generator
// (tools/tablegen/nyquist_tables.cpp) searches each again and fails when the search and the pin
// disagree. Beside them the row of the divisor 147/160: a stage of a chain through bridge that runs
// at bridge's 44.1 kHz side below a 48 kHz lowest rate, its passband tightened by that fraction.
#ifndef CATENAE_DETAIL_RATIONAL_PINS_H
#define CATENAE_DETAIL_RATIONAL_PINS_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "catenae/detail/abi.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            /// The bands a profile pins, in the order of a row's entries.
            inline constexpr std::array<std::size_t, 5> k_rational_bands = {2, 3, 4, 6, 8};

            /// One design divisor's pins: m for each band of k_rational_bands.
            struct rational_pin_row {
                std::uint32_t               divisor;         ///< the stage's lower rate over the chain's lowest
                std::array<std::uint8_t, 5> taps_per_branch; ///< m, by band
            };

            /// A profile's numbers: its stopband, its passband as a fraction of the chain's lowest rate,
            /// and its pins at every design divisor within a family.
            struct rational_profile_pins {
                unsigned                        attenuation_db; ///< A
                std::uint32_t                   passband_num;   ///< f_pass / r_min, its numerator
                std::uint32_t                   passband_den;   ///< and its denominator
                std::array<rational_pin_row, 7> rows;           ///< the divisors 1, 2, 3, 4, 6, 8, 12
                std::array<std::uint8_t, 5>     bridge_rate;    ///< m by band at the divisor 147/160
            };

            /// super_economy: 70 dB, the passband 1/3 of the lowest rate (16 kHz at 48 kHz).
            inline constexpr rational_profile_pins k_super_economy_pins = {70,
                                                                           1,
                                                                           3,
                                                                           {{{1, {8, 8, 8, 7, 7}},
                                                                             {2, {4, 4, 4, 5, 5}},
                                                                             {3, {4, 4, 4, 5, 5}},
                                                                             {4, {4, 4, 3, 4, 4}},
                                                                             {6, {4, 3, 3, 4, 4}},
                                                                             {8, {4, 3, 3, 3, 3}},
                                                                             {12, {3, 3, 3, 3, 3}}}},
                                                                           {9, 9, 9, 9, 9}};
            /// economy, the default: 70 dB, 3/8 (18 kHz at 48 kHz).
            inline constexpr rational_profile_pins k_economy_pins = {70,
                                                                     3,
                                                                     8,
                                                                     {{{1, {10, 10, 10, 10, 10}},
                                                                       {2, {5, 4, 4, 5, 5}},
                                                                       {3, {4, 4, 4, 5, 5}},
                                                                       {4, {4, 4, 4, 5, 5}},
                                                                       {6, {4, 3, 3, 4, 4}},
                                                                       {8, {4, 3, 3, 4, 4}},
                                                                       {12, {4, 3, 3, 3, 3}}}},
                                                                     {13, 13, 13, 13, 13}};
            /// balanced: 70 dB, 19/48 (19 kHz at 48 kHz).
            inline constexpr rational_profile_pins k_balanced_pins = {70,
                                                                      19,
                                                                      48,
                                                                      {{{1, {12, 12, 12, 12, 12}},
                                                                        {2, {5, 5, 5, 5, 5}},
                                                                        {3, {4, 4, 4, 5, 5}},
                                                                        {4, {4, 4, 4, 5, 5}},
                                                                        {6, {4, 3, 3, 4, 4}},
                                                                        {8, {4, 3, 3, 4, 4}},
                                                                        {12, {4, 3, 3, 3, 3}}}},
                                                                      {17, 17, 17, 17, 17}};
            /// transparent: 120 dB, 5/12 (20 kHz at 48 kHz).
            inline constexpr rational_profile_pins k_transparent_pins = {120,
                                                                         5,
                                                                         12,
                                                                         {{{1, {25, 25, 25, 25, 25}},
                                                                           {2, {9, 8, 8, 8, 8}},
                                                                           {3, {9, 7, 7, 7, 7}},
                                                                           {4, {9, 7, 7, 7, 7}},
                                                                           {6, {9, 7, 5, 7, 7}},
                                                                           {8, {9, 7, 5, 7, 7}},
                                                                           {12, {6, 7, 5, 7, 7}}}},
                                                                         {44, 44, 44, 44, 44}};

            /// The index of a band in k_rational_bands, or its size when the band is not one.
            constexpr std::size_t rational_band_index(std::size_t band) noexcept {
                std::size_t index = k_rational_bands.size();
                for (std::size_t i = 0; i < k_rational_bands.size(); ++i) {
                    index = k_rational_bands[i] == band ? i : index;
                }
                return index;
            }

            /// The pinned m of a band at the divisor 147/160, or 0 when the band is not one.
            constexpr std::size_t rational_bridge_rate_m(const rational_profile_pins& p, std::size_t band) noexcept {
                const std::size_t index = rational_band_index(band);
                return index == k_rational_bands.size() ? std::size_t{0} : std::size_t{p.bridge_rate[index]};
            }

            /// The pinned m of a band at a design divisor, or 0 when the profile pins none there.
            constexpr std::size_t rational_pinned_m(const rational_profile_pins& p, std::size_t band,
                                                    std::uint32_t divisor) noexcept {
                const std::size_t index = rational_band_index(band);
                if (index == k_rational_bands.size()) {
                    return 0;
                }
                for (const rational_pin_row& row : p.rows) {
                    if (row.divisor == divisor) {
                        return row.taps_per_branch[index];
                    }
                }
                return 0;
            }

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_DETAIL_RATIONAL_PINS_H
