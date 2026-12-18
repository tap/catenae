/// @file unit.h
/// @brief The units a control carries: tags named in a control port's type, and each one's format.
///
/// A control is one channel of numbers, one a frame, in a stated unit, and its unit is a type: a
/// tag in namespace `unit`, never made, only named, as a `named` stage's name is. Five are
/// declared. `unit::frequency` is a fraction of Nyquist, c = 2 f / fs, so 1 is Nyquist;
/// `unit::octaves` is octaves about Nyquist, log2 of that fraction, 0 at Nyquist; `unit::level` is
/// a linear factor, signed; `unit::phase` is half-cycles on [-1, 1), wrapping; `unit::frames` is a
/// time in frames, fractional, needing no rate. A control's format is `float` or `double` where its
/// stage's is, and in fixed point the unit's own, whatever the format of the stage's audio: q31 for
/// a frequency and a phase, Q7.24 (`fixed<std::int32_t, 24>`) for octaves, Q4.27 for a level and
/// Q23.8 (`fixed<std::int32_t, 8>`) for frames. `control_format_t<S, Unit>` is that format for a stage of
/// sample type `S`, which `control_port_for<S, Unit>` (`catenae/port.h`) names a port by.
///
/// | Contract  |                                                                                    |
/// |-----------|------------------------------------------------------------------------------------|
/// | Units     | `unit::frequency`, `octaves`, `level`, `phase` and `frames`: tags, never made      |
/// | Frequency | a fraction of Nyquist, c = 2 f / fs; q31 in fixed point                            |
/// | Octaves   | log2 of that fraction, 0 at Nyquist; Q7.24 in fixed point                          |
/// | Level     | a linear factor, signed; Q4.27 in fixed point                                      |
/// | Phase     | half-cycles on [-1, 1), wrapping; q31 in fixed point                               |
/// | Frames    | a time in frames, fractional; Q23.8 in fixed point                                 |
/// | Format    | `control_format_t<S, Unit>`: `S` in `float` and `double`, the unit's own otherwise |
///
/// Its requirements, @reqref{CAT-UNIT-001} and @reqref{CAT-UNIT-002}, are in
/// `requirements/unit.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_UNIT_H
#define CATENAE_UNIT_H

#include <cstdint>
#include <type_traits>

#include "catenae/namespace.h"
#include "catenae/sample_format.h"

CATENAE_BEGIN_NAMESPACE


/// The units a control carries. Each is a tag, declared and never defined: a control port names
/// one in its type.
namespace unit {

    struct frequency; ///< a fraction of Nyquist, c = 2 f / fs, 1 at Nyquist
    struct octaves;   ///< octaves about Nyquist, log2 c, 0 at Nyquist
    struct level;     ///< a linear factor, signed
    struct phase;     ///< half-cycles on [-1, 1), wrapping
    struct frames;    ///< a time in frames, fractional

} // namespace unit


namespace detail {

    /// A unit's own fixed-point format; no other type is a unit.
    template <typename Unit>
    struct unit_format {
        static constexpr bool k_is_unit = false;
        using type                      = void;
    };

    template <>
    struct unit_format<unit::frequency> {
        static constexpr bool k_is_unit = true;
        using type                      = q31;
    };

    template <>
    struct unit_format<unit::octaves> {
        static constexpr bool k_is_unit = true;
        using type                      = q7_24;
    };

    template <>
    struct unit_format<unit::level> {
        static constexpr bool k_is_unit = true;
        using type                      = q4_27;
    };

    template <>
    struct unit_format<unit::phase> {
        static constexpr bool k_is_unit = true;
        using type                      = q31;
    };

    template <>
    struct unit_format<unit::frames> {
        static constexpr bool k_is_unit = true;
        using type                      = q23_8;
    };

    /// What control_format_t names, once the unit and the sample type are known to be ones.
    template <typename S, typename Unit>
    struct control_format {
        static_assert(unit_format<Unit>::k_is_unit,
                      "catenae: a control's unit is one of unit::frequency, unit::octaves, unit::level, "
                      "unit::phase and unit::frames");
        static_assert(is_sample_format<S>::value, "catenae: a control's stage has a sample format");
        using type = std::conditional_t<std::is_floating_point<S>::value, S, typename unit_format<Unit>::type>;
    };

} // namespace detail


/// Whether a type is one of the five units.
template <typename Unit>
struct is_unit : std::bool_constant<detail::unit_format<Unit>::k_is_unit> {};

/// The format of a control of `Unit` taken by a stage of sample type `S`: `S` itself in `float`
/// and `double`, the unit's own fixed-point format otherwise, whatever the stage's audio is.
template <typename S, typename Unit>
using control_format_t = typename detail::control_format<S, Unit>::type;


CATENAE_END_NAMESPACE

#endif // CATENAE_UNIT_H
