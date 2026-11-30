/// @file profile.h
/// @brief The four quality profiles the converters share: a stopband and a passband edge as a
/// fraction of a chain's lowest rate, each a type a stage's design is chosen by (PLAN.md 3.3).
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Profiles   | `super_economy`, `economy` (the default), `balanced`, `transparent`: types,  |
/// |            | never run-time objects; a stage names one as a template argument (3.3, CF)   |
/// | Numbers    | `attenuation_db`, the stopband A; `passband`, f_pass over the chain's lowest  |
/// |            | rate r_min: 70 dB at 1/3, 3/8 and 19/48, and 120 dB at 5/12 (16, 18, 19 and  |
/// |            | 20 kHz at 48 kHz)                                                            |
/// | Transition | a stage's stopband starts at r - f_pass of its lower rate r: symmetric about |
/// |            | its band edge, the Nyquist structure's                                        |
/// | Pins       | each profile's designs by band and design divisor (`detail/rational_pins.h`): |
/// |            | the shortest whose Kaiser window, beta for A + 4 dB, meets A with 1 dB spare  |
/// |            | on a 16384-point grid                                                         |
/// | Method     | SampleRateTap's profiles (rational/design.h at 4496888, NOTICE.md), the      |
/// |            | family's four names at the same numbers                                      |
/// | Rationale  | D16, D37, PLAN.md 3.3                                                         |
///
/// @req{CAT-PROFILE-001} Each profile's attenuation and passband are the card's, and its pins
/// are SampleRateTap's at every design divisor within a family: the shortest design that meets
/// its stopband with 1 dB to spare at the relaxed passband, as the table generator searches.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_PROFILE_H
#define CATENAE_PROFILE_H

#include <type_traits>

#include "catenae/detail/abi.h"
#include "catenae/detail/rational_pins.h"
#include "catenae/ratio.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        /// @brief The voice and communications tier: 70 dB, flat to 1/3 of the lowest rate.
        struct super_economy {
            static constexpr unsigned attenuation_db = detail::k_super_economy_pins.attenuation_db; ///< A
            static constexpr ratio    passband{detail::k_super_economy_pins.passband_num,
                                            detail::k_super_economy_pins.passband_den}; ///< f_pass / r_min
        };

        /// @brief The default, speed first: 70 dB, flat to 3/8 of the lowest rate.
        struct economy {
            static constexpr unsigned attenuation_db = detail::k_economy_pins.attenuation_db; ///< A
            static constexpr ratio    passband{detail::k_economy_pins.passband_num,
                                            detail::k_economy_pins.passband_den}; ///< f_pass / r_min
        };

        /// @brief 70 dB, flat to 19/48 of the lowest rate.
        struct balanced {
            static constexpr unsigned attenuation_db = detail::k_balanced_pins.attenuation_db; ///< A
            static constexpr ratio    passband{detail::k_balanced_pins.passband_num,
                                            detail::k_balanced_pins.passband_den}; ///< f_pass / r_min
        };

        /// @brief The pristine tier: 120 dB, flat to 5/12 of the lowest rate.
        struct transparent {
            static constexpr unsigned attenuation_db = detail::k_transparent_pins.attenuation_db; ///< A
            static constexpr ratio    passband{detail::k_transparent_pins.passband_num,
                                            detail::k_transparent_pins.passband_den}; ///< f_pass / r_min
        };

        namespace detail {
            template <typename Profile>
            inline constexpr bool k_not_a_profile = false;

            /// A profile's pins, or no such member: only the four profiles are.
            template <typename Profile>
            struct profile_pins {
                static_assert(k_not_a_profile<Profile>,
                              "catenae: a profile is super_economy, economy, balanced or transparent");
            };
            template <>
            struct profile_pins<super_economy> {
                static constexpr const rational_profile_pins& value = k_super_economy_pins; ///< its pins
            };
            template <>
            struct profile_pins<economy> {
                static constexpr const rational_profile_pins& value = k_economy_pins; ///< its pins
            };
            template <>
            struct profile_pins<balanced> {
                static constexpr const rational_profile_pins& value = k_balanced_pins; ///< its pins
            };
            template <>
            struct profile_pins<transparent> {
                static constexpr const rational_profile_pins& value = k_transparent_pins; ///< its pins
            };
        } // namespace detail

        /// Whether a type is one of the four profiles.
        template <typename T>
        inline constexpr bool is_profile_v = std::is_same<T, super_economy>::value || std::is_same<T, economy>::value
                                             || std::is_same<T, balanced>::value || std::is_same<T, transparent>::value;

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_PROFILE_H
