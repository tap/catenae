/// @file iir_phase.h
/// @brief What the recursive stages by 2 and by 3 share: the phase variant, the format index, the residue bound.
///
/// `iir_halfband.h` and `iir_thirdband.h` include this header, and a caller names `iir_phase` through either.
/// A stage is named in one of two phase variants. `iir_phase::nonlinear` makes every path a cascade of
/// allpass sections: the fewest multiplies, the delay rising to the band edge. `iir_phase::near_linear` makes
/// one path a pure delay, so the passband is delayed by it within a deviation (Renfors and Saramaki 1987). A
/// generated design holds its numbers once per format, and a stage states its residue as a float: a count of
/// its format's smallest values, or float's smallest positive value where that rounds to zero. It has no
/// requirements of its own: what it holds is pinned through the two stages'.
///
/// | Contract    |                                                                                                 |
/// |-------------|-------------------------------------------------------------------------------------------------|
/// | For         | `iir_halfband.h` and `iir_thirdband.h`, which include it                                        |
/// | `iir_phase` | `nonlinear`, every path allpass sections; `near_linear`, one path a pure delay                  |
/// | Formats     | a design's per-format arrays hold float, double, Q15 and Q31 in that order; Q4.27 reads Q31's   |
/// | Residue     | a factor times a format's value, as a float; float's smallest positive value where that is zero |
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
