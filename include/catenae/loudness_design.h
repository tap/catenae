/// @file loudness_design.h
/// @brief K-weighting: ITU-R BS.1770-4's two-stage pre-filter at any rate, carried from its 48 kHz coefficients.
///
/// K-weighting is ITU-R BS.1770-4's two-stage pre-filter: the spherical head's shelf, then the RLB
/// high-pass. `k_weighting_design<S>::from_spec(loudness_spec{rate})` returns it as a `biquad_design<S, 2>`, as
/// `loudness_meter` runs it and as a `biquad<S, Ch, 2>` stage can. At 48 kHz it is the standard's
/// Tables 1 and 2, as published. At another rate each table's section is taken as the bilinear
/// transform of an analog section (Vh s^2 + Vb s / Q + Vl) / (s^2 + s / Q + 1), s pre-warped at its
/// f0, and the transform is inverted exactly from the coefficients: K^2 = (1 + a1 + a2) / (1 - a1 +
/// a2), K / Q = 2 (1 - a2) / (1 - a1 + a2), Vl = (b0 + b1 + b2) / (1 + a1 + a2), Vh = (b0 - b1 +
/// b2) / (1 - a1 + a2), Vb = (b0 - b2) / (1 - a2) and f0 = 48000 atan(K) / pi; the section is then
/// made again at the rate, pre-warped at the same f0 (Oppenheim and Schafer, "Discrete-Time Signal
/// Processing", 3rd ed., 7.2). The shelf is f0 1681.974 Hz, Q 0.70718, Vh 1.58486, Vb 1.25872 and
/// Vl 1; the high-pass f0 38.13547 Hz, Q 0.50033 and Vh 1.00499.
///
/// In fixed point `biquad_design`'s L-infinity rule scales the sections, the high-pass carrying the
/// shelf's +4 dB with a gain shift of 1, since the shelf's b1, -2.69 at 48 kHz, is past Q2.30. q15
/// refuses 44.1 and 48 kHz, and its loudness meter filters as q31 (`loudness_meter.h`). The
/// design's numbers are the biquad design's: its latency is the group delay at 997 Hz, BS.1770's
/// reference frequency (-1.31 frames at 48 kHz, where the shelf's phase leads), its largest
/// departure is over the 1,025 points from 0 to 1/2 within 3 dB of the largest gain, the cookbook's
/// rule, and its tails and residue are as `biquad_design` computes them. `from_spec()` runs outside the
/// audio path, in double. At the worst of 44.1, 48 and 96 kHz (Bench run 46089381559) it takes
/// 44.3 M instructions on the Cortex-M33, whose double is software, and 1.3 M on the M55, with
/// 2,240 B of stack static on the M33 and 2,232 painted; in q31 (Bench run 46172876014) 49.5 M and
/// 1.4 M, 2,304 B and 2,296. A target that cannot afford it takes a table, as examples/loudness.h
/// does in float and in q31.
///
/// | Contract    |                                                                                                   |
/// |-------------|---------------------------------------------------------------------------------------------------|
/// | A design    | `k_weighting_design<S>::from_spec(loudness_spec{rate})`: a `biquad_design<S, 2>`,                 |
/// |             | the shelf, then the RLB high-pass                                                                 |
/// | 48 kHz      | BS.1770-4 Tables 1 and 2, as published                                                            |
/// | Any rate    | each section's bilinear transform inverted from the 48 kHz coefficients, made again at the rate   |
/// | Agreement   | with the 48 kHz response from 20 Hz to 20 kHz, within the numbers of @reqref{CAT-K-WEIGHTING-001} |
/// | Fixed point | the L-infinity rule, a gain shift of 1; within the numbers of @reqref{CAT-K-WEIGHTING-002}        |
/// | Rejects     | `status::invalid_argument` or `status::out_of_range`, as @reqref{CAT-K-WEIGHTING-002} lists       |
/// | Numbers     | the biquad design's: latency the group delay at 997 Hz, -1.31 frames at 48 kHz                    |
/// | Cost        | `from_spec()` outside the audio path, in double; a table where a target cannot afford it          |
/// | Formats     | float, double, q15, q31, Q4.27; q15 refuses 44.1 and 48 kHz                                       |
///
/// Its requirements, @reqref{CAT-K-WEIGHTING-001} to @reqref{CAT-K-WEIGHTING-002}, are in
/// `requirements/loudness_design.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_LOUDNESS_DESIGN_H
#define CATENAE_LOUDNESS_DESIGN_H

#include <array>
#include <cstddef>
#include <type_traits>

#include "catenae/biquad_design.h"
#include "catenae/detail/biquad_kernel.h"
#include "catenae/detail/recursive_tail.h"
#include "catenae/expected.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    // The compiled designer (src/loudness_design.cpp): design-time arithmetic in double.

    /// BS.1770-4's Tables 1 and 2, the shelf then the high-pass, at 48 kHz, as published.
    std::array<biquad_row<double>, 2> k_weighting_tables() noexcept;

    /// The K-weighting's two sections at `sample_rate_hz`, normalised, in double; the
    /// card's statuses, `low` the format's `min_frequency`. Checks the rate, not the
    /// format: `from_spec()` does that.
    expected<std::array<biquad_row<double>, 2>, status> k_weighting_sections(double sample_rate_hz,
                                                                             double low) noexcept;

    /// The latency by the card's rule.
    stage_latency k_weighting_latency(span<const biquad_row<double>> sections, double sample_rate_hz) noexcept;

} // namespace detail


/// What the K-weighting and the loudness meter are asked for: the rate they run at.
/// `loudness_spec{}` is 48 kHz.
struct loudness_spec {
    double sample_rate_hz = 48000.0; ///< frames per second

    /// A copy with this `sample_rate_hz`.
    constexpr loudness_spec with_sample_rate_hz(double value) const noexcept {
        return with(*this, &loudness_spec::sample_rate_hz, value);
    }
};


/// The K-weighting of BS.1770-4 at a rate, as two biquad sections in S.
template <typename S>
class k_weighting_design {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                      || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                  "catenae: a K-weighting design is float, double, q15, q31 or Q4.27");

  public:
    using design_type = biquad_design<S, 2>; ///< what from_spec() returns

    /// The K-weighting at `sample_rate_hz` (the card's statuses). Outside the audio path.
    static expected<design_type, status> from_spec(const loudness_spec& spec) noexcept {
        const double                                                      sample_rate_hz = spec.sample_rate_hz;
        const expected<std::array<detail::biquad_row<double>, 2>, status> exact =
            detail::k_weighting_sections(sample_rate_hz, min_frequency<S>);
        if (!exact) {
            return unexpected(exact.error());
        }
        // Taken once, where the compiler sees it is there: no check is left to reach a handler.
        const std::array<detail::biquad_row<double>, 2> sections = *exact;
        return design_type::from_double(
            sections, detail::k_weighting_latency(span<const detail::biquad_row<double>>(sections), sample_rate_hz));
    }
};


CATENAE_END_NAMESPACE

#endif // CATENAE_LOUDNESS_DESIGN_H
