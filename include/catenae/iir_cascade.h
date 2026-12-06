/// @file iir_cascade.h
/// @brief `iir_up_by` and `iir_down_by`: the recursive stages by 2 and by 3 in cascade.
///
/// A cascade is a `chain<>` of `iir_halfband.h`'s and `iir_thirdband.h`'s stages and nothing of its own: its
/// ports, arrival, latency, tail and memory are the chain's. By 2, 4, 8 and 16 it is half-bands alone; by 3,
/// 6, 12 and 24, one stage by 3 at the high-rate end, first going down and last going up, and the half-bands
/// by Factor / 3. Each stage's design divisor is its lower rate over the cascade's: down by 12 is `iir_down3`
/// at 4, then `iir_down2` at 2 and at 1; up by 12 is `iir_up2` at 1 and at 2, then `iir_up3` at 4. So every
/// stage holds A on what folds onto, or images from, the band to p of the cascade's lower rate. The
/// half-bands' cascades are SampleRateTap's rational/iir_chain.h at 4496888 (NOTICE.md); with a stage by 3
/// the order is the cheapest measured on the Cortex-M4F in five cases of six, and up by 12 the same order by
/// choice. It assumes what its stages assume of their caller.
///
/// | Contract   |                                                                                                     |
/// |------------|-----------------------------------------------------------------------------------------------------|
/// | Type       | a `chain<>` of the stages: its ports, ratio, arrival, state and tail are the chain's                |
/// | Factors    | 2, 4, 8 and 16, half-bands alone; 3, 6, 12 and 24, with one stage by 3; no other compiles           |
/// | Order      | the stage by 3 at the high-rate end, first going down and last going up                             |
/// | Divisors   | each stage's design divisor is its lower rate over the cascade's                                    |
/// | Configured | by its type: one `Profile` and one `iir_phase` for every stage                                      |
/// | Latency    | the stages' summed, in output frames; near-linear, down and up again is whole high-rate frames      |
/// | Residue    | a stage's own, carried through the stages after it: a flush leaves what the stage at divisor 1 does |
/// | Guard band | `guard_band.h`'s filter at the cascade's lower rate, its `Kind` the phase's                         |
/// | Formats    | float, double, q15, q31, Q4.27                                                                      |
/// | Limits     | a near-linear round trip with a stage by 3 cancels to -55 dB; the folds' power sum is not held to A |
///
/// A passband tone less its near-linear round trip, delayed, cancels to -55 dB with a stage by 3, where the
/// half-bands alone hold -60, and to -106 dB at transparent, anywhere to the passband's edge. A passband
/// frequency takes one fold from each half-band and two from the stage by 3, each A down; their power sum
/// could reach 7 dB above -A by 24, and the designs' reaches 3.2 dB.
///
/// Its requirements, @reqref{CAT-IIR-CASCADE-001} to @reqref{CAT-IIR-CASCADE-006}, are in
/// `requirements/iir_cascade.sdoc`, its limits @reqref{CAT-IIR-CASCADE-005} and @reqref{CAT-IIR-CASCADE-006}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_IIR_CASCADE_H
#define CATENAE_IIR_CASCADE_H

#include "catenae/iir_halfband.h"
#include "catenae/iir_thirdband.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// Whether a cascade by `factor` has a stage by 3: 3, 6, 12 and 24.
    constexpr bool iir_cascade_by3(std::size_t factor) noexcept {
        return factor == 3 || factor == 6 || factor == 12 || factor == 24;
    }

    /// The half-bands in a cascade by `factor`: 1 to 4 for 2 to 16 and 0 to 3 for 3 to 24; 0 for
    /// a factor that is neither.
    constexpr std::size_t iir_cascade_halves(std::size_t factor) noexcept {
        const std::size_t by2 = iir_cascade_by3(factor) ? factor / 3 : factor;
        return by2 == 2    ? std::size_t{1}
               : by2 == 4  ? std::size_t{2}
               : by2 == 8  ? std::size_t{3}
               : by2 == 16 ? std::size_t{4}
                           : std::size_t{0};
    }

    template <typename S, std::size_t Ch, std::size_t Factor, typename Profile, iir_phase Phase, bool Up, bool By3,
              typename Index>
    struct iir_cascade_of;

    /// Half-bands alone: up from the low rate at the divisors 1 to Factor / 2, down to it from
    /// Factor / 2 to 1.
    template <typename S, std::size_t Ch, std::size_t Factor, typename Profile, iir_phase Phase, bool Up,
              std::size_t... I>
    struct iir_cascade_of<S, Ch, Factor, Profile, Phase, Up, false, std::index_sequence<I...>> {
        static_assert(sizeof...(I) != 0, "catenae: a recursive cascade is by 2, 4, 8 or 16, or by 3, 6, 12 or 24, the "
                                         "factors the designs' divisors cover");

        using type = std::conditional_t<
            Up, chain<iir_up2<S, Ch, Profile, static_cast<std::uint32_t>(std::size_t{1} << I), Phase>...>,
            chain<iir_down2<S, Ch, Profile, static_cast<std::uint32_t>((Factor / 2) >> I), Phase>...>>;
    };

    /// With the stage by 3 at the high-rate end, at the divisor Factor / 3: after the half-bands
    /// going up, before them going down.
    template <typename S, std::size_t Ch, std::size_t Factor, typename Profile, iir_phase Phase, bool Up,
              std::size_t... I>
    struct iir_cascade_of<S, Ch, Factor, Profile, Phase, Up, true, std::index_sequence<I...>> {
        using type = std::conditional_t<
            Up,
            chain<iir_up2<S, Ch, Profile, static_cast<std::uint32_t>(std::size_t{1} << I), Phase>...,
                  iir_up3<S, Ch, Profile, static_cast<std::uint32_t>(Factor / 3), Phase>>,
            chain<iir_down3<S, Ch, Profile, static_cast<std::uint32_t>(Factor / 3), Phase>,
                  iir_down2<S, Ch, Profile, static_cast<std::uint32_t>((Factor / 6) >> I), Phase>...>>;
    };

} // namespace detail


/// Down by `Factor` (2, 4, 8 or 16, or 3, 6, 12 or 24) through recursive stages, each designed
/// at its own rate: a `chain<>`.
template <typename S, std::size_t Ch, std::size_t Factor, typename Profile = economy,
          iir_phase Phase = iir_phase::nonlinear>
using iir_down_by =
    typename detail::iir_cascade_of<S, Ch, Factor, Profile, Phase, false, detail::iir_cascade_by3(Factor),
                                    std::make_index_sequence<detail::iir_cascade_halves(Factor)>>::type;

/// Up by `Factor` (2, 4, 8 or 16, or 3, 6, 12 or 24) through recursive stages, each designed at
/// its own rate: a `chain<>`.
template <typename S, std::size_t Ch, std::size_t Factor, typename Profile = economy,
          iir_phase Phase = iir_phase::nonlinear>
using iir_up_by = typename detail::iir_cascade_of<S, Ch, Factor, Profile, Phase, true, detail::iir_cascade_by3(Factor),
                                                  std::make_index_sequence<detail::iir_cascade_halves(Factor)>>::type;


CATENAE_END_NAMESPACE

#endif // CATENAE_IIR_CASCADE_H
