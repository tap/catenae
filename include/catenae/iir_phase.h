/// @file iir_phase.h
/// @brief What the recursive stages by 2 and by 3 share: the phase variant a stage is named in,
/// where a format's numbers sit in a generated design, and the bound a residue is stated as.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | For        | `iir_halfband.h` and `iir_thirdband.h`, which include it; a caller names     |
/// |            | `iir_phase` through either                                                   |
/// | `iir_phase`| `nonlinear`: every path a cascade of allpass sections, the fewest multiplies,|
/// |            | the delay rising to the band edge. `near_linear`: one path a pure delay, the |
/// |            | passband delayed by it within a deviation                                    |
/// | Formats    | a design's per-format arrays hold float, double, Q15 and Q31 in that order;  |
/// |            | Q4.27 reads Q31's                                                            |
/// | Rationale  | D56 (one home for what the two stages share), D37                            |
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_IIR_PHASE_H
#define CATENAE_IIR_PHASE_H

#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


/// The phase variant of a recursive stage by 2 or by 3 (SampleRateTap's I2).
enum class iir_phase : std::uint8_t {
    nonlinear,   ///< allpass paths alone: the fewest multiplies, the delay rising to the band edge
    near_linear, ///< one path a pure delay: the passband delayed by it, within a deviation
};


namespace detail {

    /// Where a format's numbers sit in a design's arrays: float, double, Q15, Q31 (Q4.27's).
    template <typename V>
    inline constexpr std::size_t k_iir_format_index =
        std::is_same<V, float>::value ? 0 : (std::is_same<V, double>::value ? 1 : (sizeof(V) == 2 ? 2 : 3));

    /// The residue bound as a float: factor times a positive v, or float's smallest positive
    /// value where that rounds to zero; 0 for a factor of 0.
    constexpr float iir_residue(double factor, double v) noexcept {
        const auto f = static_cast<float>(factor * v);
        return !(factor > 0.0) ? 0.0f : (f > 0.0f ? f : std::numeric_limits<float>::denorm_min());
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_IIR_PHASE_H
