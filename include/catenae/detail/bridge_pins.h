/// @file bridge_pins.h
/// @brief bridge's profiles as numbers: each profile's stopband, its passband edge and its taps
/// per phase in each direction, the one home of what the library's designs and the table
/// generator read.
// Copyright 2026 Timothy Place and the catenae contributors
//
// SampleRateTap's bridge profiles (bridge/include/tap/sr/bridge/design.h at 4496888, profile's
// four factories; NOTICE.md): the passband edge in Hz at the base pair, a fraction of its lower
// rate, 44.1 kHz; the stopband edge the output's Nyquist frequency (24 kHz going up, 22.05 kHz
// going down); the taps per phase the smallest even counts whose Kaiser designs meet the stopband
// with 1 dB to spare on a 12.5 Hz grid (SampleRateTap's M2 spike and its 2026-08-07 re-pin).
#ifndef CATENAE_DETAIL_BRIDGE_PINS_H
#define CATENAE_DETAIL_BRIDGE_PINS_H

#include <cstdint>

#include "catenae/detail/abi.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            /// One profile's bridge: its stopband, its passband edge and its taps per phase.
            struct bridge_profile_pins {
                unsigned      attenuation_db; ///< A, the stopband the design is made for
                std::uint32_t passband_hz;    ///< the passband edge, in Hz at 44.1 <-> 48 kHz
                std::uint32_t taps_up;        ///< T going up, 160/147
                std::uint32_t taps_down;      ///< T going down, 147/160
            };

            /// super_economy: 70 dB, flat to 16 kHz.
            inline constexpr bridge_profile_pins k_super_economy_bridge = {70, 16000, 28, 40};
            /// economy, the default: 70 dB, flat to 18 kHz.
            inline constexpr bridge_profile_pins k_economy_bridge = {70, 18000, 38, 58};
            /// balanced: 70 dB, flat to 19 kHz.
            inline constexpr bridge_profile_pins k_balanced_bridge = {70, 19000, 44, 78};
            /// transparent: 120 dB, flat to 20 kHz.
            inline constexpr bridge_profile_pins k_transparent_bridge = {120, 20000, 96, 184};

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_DETAIL_BRIDGE_PINS_H
