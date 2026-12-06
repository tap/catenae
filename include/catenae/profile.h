/// @file profile.h
/// @brief The four quality profiles the converters share: types a stage's design is chosen by.
///
/// A converter's quality profile is a stopband attenuation A and a passband edge f_pass, the
/// edge a fraction of a chain's lowest rate r_min: `super_economy`, the voice and communications
/// tier, 70 dB flat to 1/3; `economy`, the default, speed first, 70 dB to 3/8; `balanced`, 70 dB
/// to 19/48; and `transparent`, 120 dB to 5/12 (16, 18, 19 and 20 kHz at 48 kHz). A profile is a
/// type, never a run-time object, and a stage names one as a template argument. A stage's
/// stopband starts at r - f_pass of its lower rate r, symmetric about its band edge, as the
/// Nyquist structure is. Each profile's designs are pinned by band and design divisor
/// (`detail/rational_pins.h`): the shortest whose Kaiser window, its beta chosen for A + 4 dB,
/// meets A with 1 dB to spare on a 16384-point grid. The profiles and their numbers are carried
/// from SampleRateTap's `rational/design.h` at `4496888` (NOTICE.md).
///
/// | Contract   |                                                                                               |
/// |------------|-----------------------------------------------------------------------------------------------|
/// | Profiles   | `super_economy`, `economy` (the default), `balanced`, `transparent`: types, never objects     |
/// | Numbers    | `attenuation_db` A and `passband` f_pass / r_min: 70 dB at 1/3, 3/8 and 19/48; 120 dB at 5/12 |
/// | Transition | a stage's stopband starts at r - f_pass of its lower rate r: symmetric about its band edge    |
/// | Pins       | per band and design divisor (`detail/rational_pins.h`): the shortest that meets A, 1 dB spare |
///
/// Its requirement, @reqref{CAT-PROFILE-001}, is in `requirements/profile.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_PROFILE_H
#define CATENAE_PROFILE_H

#include <type_traits>

#include "catenae/detail/rational_pins.h"
#include "catenae/namespace.h"
#include "catenae/ratio.h"

CATENAE_BEGIN_NAMESPACE


/// The voice and communications tier: 70 dB, flat to 1/3 of the lowest rate.
struct super_economy {
    static constexpr unsigned attenuation_db = detail::k_super_economy_pins.attenuation_db; ///< A
    static constexpr ratio    passband{detail::k_super_economy_pins.passband_num,
                                    detail::k_super_economy_pins.passband_den}; ///< f_pass / r_min
};


/// The default, speed first: 70 dB, flat to 3/8 of the lowest rate.
struct economy {
    static constexpr unsigned attenuation_db = detail::k_economy_pins.attenuation_db; ///< A
    static constexpr ratio    passband{detail::k_economy_pins.passband_num,
                                    detail::k_economy_pins.passband_den}; ///< f_pass / r_min
};


/// 70 dB, flat to 19/48 of the lowest rate.
struct balanced {
    static constexpr unsigned attenuation_db = detail::k_balanced_pins.attenuation_db; ///< A
    static constexpr ratio    passband{detail::k_balanced_pins.passband_num,
                                    detail::k_balanced_pins.passband_den}; ///< f_pass / r_min
};


/// The pristine tier: 120 dB, flat to 5/12 of the lowest rate.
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


CATENAE_END_NAMESPACE

#endif // CATENAE_PROFILE_H
