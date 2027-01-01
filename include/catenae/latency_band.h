/// @file latency_band.h
/// @brief `latency_band`: the frequencies over which a caller's own sections state a latency's deviation.
///
/// A recursive filter delays each frequency its own way, so its latency is a pair: a nominal, the
/// group delay at one frequency, and a deviation, the furthest the delay departs from it over a
/// band. A designer knows which band its response means. A caller's own sections (`biquad_rows`,
/// `svf_rows`) say nothing of theirs, so the caller names it. `latency_band::everywhere`, the
/// default of both, is for a filter that passes every frequency, a bell, a shelf or an all-pass,
/// and states the most: it reads each frequency at which the gain is at least a millionth of the
/// largest, 120 dB under it. Below that the filter passes nothing, and a numerator's zero that
/// rounding has left beside the unit circle can have a delay of millions of frames there.
/// `latency_band::passband` is for a filter with a stopband, and reads where the power gain is at
/// least 0.4921875 of the largest, 3.08 dB under it, as the designers read a low-pass. A cut read
/// by its passband leaves out its own centre, and a boost all but its own centre, where the delay
/// departs the furthest.
///
/// | Contract     |                                                                                        |
/// |--------------|----------------------------------------------------------------------------------------|
/// | `everywhere` | every frequency whose gain is at least a millionth of the largest                      |
/// | `passband`   | every frequency whose power gain is at least 0.4921875 of the largest                  |
/// | Used as      | a member of `biquad_rows` and of `svf_rows`, whose default is `everywhere`             |
/// | Size         | an unsigned byte; `latency_band{}` is `everywhere`                                     |
/// | Refused      | by `from_rows()`, a value that is neither: `status::invalid_argument`                  |
///
/// Its requirement, @reqref{CAT-LATENCY-BAND-001}, is in `requirements/latency_band.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_LATENCY_BAND_H
#define CATENAE_LATENCY_BAND_H

#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


/// The frequencies a latency's deviation is read over.
enum class latency_band : std::uint8_t {
    everywhere, ///< every frequency the filter passes, down to a millionth of its largest gain
    passband,   ///< within 3.08 dB of the largest gain
};


namespace detail {

    /// Whether a band is one of the two.
    constexpr bool names_a_band(latency_band band) noexcept {
        return band == latency_band::everywhere || band == latency_band::passband;
    }

    /// The exact tail a design of a caller's sections does not reach, in frames: half of what the
    /// 32-bit counter of a chain's flush holds.
    inline constexpr std::size_t k_rows_tail_limit = std::size_t{1} << 31U;

    /// Whether the numbers worked out of a caller's sections are a design's: a finite latency,
    /// tails under that limit and a residue under full scale.
    constexpr bool rows_numbers_ok(float nominal, float deviation, std::size_t tail_frames,
                                   std::size_t practical_tail_frames, float flush_residue) noexcept {
        constexpr float most = std::numeric_limits<float>::max();
        return nominal <= most && nominal >= -most && deviation <= most && tail_frames < k_rows_tail_limit
               && practical_tail_frames < k_rows_tail_limit && flush_residue < 1.0f;
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_LATENCY_BAND_H
