/// @file true_peak_interpolator.h
/// @brief BS.1770-4 Annex 2's interpolator: its taps, and one frame's four points from its last 12
/// frames.
///
/// ITU-R BS.1770-4 Annex 2 interpolates a signal four times by an order-48, four-phase FIR; its
/// table's four rows, each dotted with a channel's last 12 frames oldest first, are the four
/// interpolated points of the newest frame, at 5.875, 5.625, 5.375 and 5.125 frames before it.
/// `true_peak_interpolator<S>` holds the Annex's taps as published, multiples of 2^-13, in the type
/// a point is summed in, `point_type`: the sample's own type when it floats, where they are exact,
/// and for a fixed-point format an integer wide enough to hold the sum exactly, `int32_t` from 16-bit
/// storage and `int64_t` from 32-bit storage, the taps their integers and a point in units of 2^-13
/// of the sample's word. `points` gives the four, summed in `point_type`, products in tap order: a
/// floating point rounds as its format does, an integer one is exact under any compiler flags. It
/// takes no magnitude and no largest, so what a NaN or an infinity does to a peak is each caller's
/// rule: `true_peak_meter` lets a NaN win. It is the meter's interpolator, public so that a stage
/// outside the library reads the Annex's points as the meter does, bit for bit.
///
/// | Contract    |                                                                                                  |
/// |-------------|--------------------------------------------------------------------------------------------------|
/// | For         | a meter or a stage that reads a true peak, inside the library or outside it                      |
/// | `taps`      | the Annex's four rows of 12, in `point_type`: exact multiples of 2^-13, or their integers         |
/// | `points`    | one frame's four points from its last 12 frames, oldest first, each a row dotted with them       |
/// | Point type  | S's storage when floating; `int32_t` from 16-bit storage, `int64_t` from 32-bit storage          |
/// | Arithmetic  | in S, products in tap order, when floating; exact in integers when fixed, the largest 2.023 x FS |
/// | Delay       | the newest frame n's points at n - 5.875, -5.625, -5.375 and -5.125 frames                       |
/// | Cost        | 48 multiply-adds a frame and channel                                                             |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add can move a float point by an ULP |
/// | Formats     | float, double, q15, q31, Q4.27                                                                   |
///
/// Its requirements, @reqref{CAT-TRUE-PEAK-INTERPOLATOR-001} to @reqref{CAT-TRUE-PEAK-INTERPOLATOR-004},
/// are in `requirements/true_peak_interpolator.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TRUE_PEAK_INTERPOLATOR_H
#define CATENAE_TRUE_PEAK_INTERPOLATOR_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"

CATENAE_BEGIN_NAMESPACE


/// BS.1770-4 Annex 2's interpolator for a format S: its taps and one frame's four points.
template <typename S>
struct true_peak_interpolator {
    /// What a point is summed in: S's own type when it floats; an integer that holds the sum
    /// exactly when it is fixed, 32 bits from 16-bit storage and 64 from 32-bit storage.
    using point_type = std::conditional_t<!format_traits<S>::is_fixed_point, storage_t<S>,
                                          std::conditional_t<sizeof(storage_t<S>) == 2, std::int32_t, std::int64_t>>;

    /// The bits the Annex's coefficients are fractions of: a fixed-point point is in units of
    /// 2^-13 of the sample's word.
    static constexpr int fraction_bits = 13;

  private:
    /// The Annex's table, phase by phase, its twelve coefficients in the Annex's order, each the
    /// integer it is times 2^-13 (0.0017089843750 is 14 x 2^-13).
    static constexpr std::array<std::array<std::int16_t, 12>, 4> k_annex = {{
        {{14, 90, -161, 272, -487, 1125, 7964, -838, 390, -218, 122, -68}},
        {{-239, 240, -424, 730, -1364, 3810, 6388, -1641, 832, -477, 271, -155}},
        {{-155, 271, -477, 832, -1641, 6388, 3810, -1364, 730, -424, 240, -239}},
        {{-68, 122, -218, 390, -838, 7964, 1125, -487, 272, -161, 90, 14}},
    }};

    static constexpr std::array<std::array<point_type, 12>, 4> build() noexcept {
        std::array<std::array<point_type, 12>, 4> table{};
        for (std::size_t k = 0; k < 4; ++k) {
            for (std::size_t j = 0; j < 12; ++j) {
                if constexpr (std::is_floating_point<point_type>::value) {
                    table[k][j] = static_cast<point_type>(k_annex[k][j]) / static_cast<point_type>(8192);
                }
                else {
                    table[k][j] = static_cast<point_type>(k_annex[k][j]);
                }
            }
        }
        return table;
    }

  public:
    /// The taps in `point_type`: exactly the Annex's numbers when S floats, their integers when it
    /// is fixed. A static member, so no call copies them.
    static constexpr std::array<std::array<point_type, 12>, 4> taps = build();

    /// The newest frame's four points from its last 12 frames, oldest first: point k is row k of
    /// the table dotted with them, summed in `point_type` in tap order.
    static std::array<point_type, 4> points(span<const storage_t<S>, 12> last_12) noexcept {
        std::array<point_type, 4> out{};
        for (std::size_t k = 0; k < 4; ++k) {
            point_type point = point_type{};
            for (std::size_t m = 0; m < 12; ++m) {
                point += taps[k][m] * static_cast<point_type>(last_12[m]);
            }
            out[k] = point;
        }
        return out;
    }
};


CATENAE_END_NAMESPACE

#endif // CATENAE_TRUE_PEAK_INTERPOLATOR_H
