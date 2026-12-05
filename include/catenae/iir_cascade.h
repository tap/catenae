/// @file iir_cascade.h
/// @brief `iir_up_by` and `iir_down_by`: the recursive stages by 2 and by 3 cascaded by 2, 4, 8
/// or 16 and by 3, 6, 12 or 24, each stage designed at its own rate.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Type       | a `chain<>` of `iir_halfband.h`'s and `iir_thirdband.h`'s stages and nothing |
/// |            | of its own: its ports, arrival, latency, tail and memory are the chain's     |
/// | Factors    | 2, 4, 8 and 16, half-bands alone; 3, 6, 12 and 24, one stage by 3 and the    |
/// |            | half-bands by Factor / 3. Another factor does not compile                    |
/// | Order      | the stage by 3 at the high-rate end, first going down and last going up      |
/// | Divisors   | each stage's design divisor is its lower rate over the cascade's: down by 12 |
/// |            | is `iir_down3` at 4, `iir_down2` at 2 and at 1; up by 12 is `iir_up2` at 1   |
/// |            | and at 2, `iir_up3` at 4. So every stage holds A on what folds onto, or      |
/// |            | images from, the band to p of the cascade's lower rate                       |
/// | Phase      | one `iir_phase` for every stage                                              |
/// | Latency    | the stages' summed, in frames of the output; near-linear, down by Factor and |
/// |            | up again delays a whole count of frames of the higher rate, and a passband   |
/// |            | tone less that delay cancels to -55 dB with a stage by 3 (the half-bands     |
/// |            | alone: -60) and to -106 dB at transparent, anywhere to the passband's edge   |
/// | Residue    | a stage's own, carried through the stages after it: a flush leaves what the  |
/// |            | stage at divisor 1 leaves (the floating near-linear one at transparent)      |
/// | Guard band | `guard_band.h`'s filter at the cascade's lower rate, its `Kind` the phase's  |
/// | Limits     | a passband frequency takes one fold from each half-band and two from the     |
/// |            | stage by 3, each A down; their power sum is not held to A: five folds by 24  |
/// |            | could reach 7 dB above it, and the designs' reach 3.2 dB                     |
/// | Formats    | float, double, q15, q31, Q4.27                                               |
/// | Method     | the half-bands' cascades are SampleRateTap's rational/iir_chain.h at 4496888 |
/// |            | (NOTICE.md); with a stage by 3 the order is the cheapest measured on the M4F |
/// |            | in five of six, and up by 12 the same order by choice                        |
/// | Rationale  | D56, D24, D29, D42, PLAN.md 3.3                                              |
///
/// @req{CAT-IIR-CASCADE-001} A cascade compiles by 2, 4, 8, 16, 3, 6, 12 or 24 alone, a refusal
/// naming its reason, and is the chain its card writes: the half-bands' by 2 to 16 are the types
/// they were before the stage by 3.
///
/// @req{CAT-IIR-CASCADE-002} Every cascade by 6, 12 and 24, both variants and directions, at every
/// profile, reproduces its pin through a run and a flush a stage at a time: double, Q15 and Q31
/// bit for bit, Q4.27 Q31's words, float within its floor of double; its own flush, zero padding,
/// gives the same frames but within the residue of a stage that cycles.
///
/// @req{CAT-IIR-CASCADE-003} A cascade by 3, 6, 12 or 24 meets the stage contract in every
/// format, its latency its stages' summed and its response's delay; the near-linear ones, down
/// and up again, delay a whole count of frames and remove any tone to the passband's edge to -55 dB
/// at the 70 dB profiles and -106 dB at transparent.
///
/// @req{CAT-IIR-CASCADE-004} Through a cascade by 6, 12 or 24, either variant, each tone that
/// folds onto a passband frequency, and each image of a passband tone, is A down; their power sum
/// is within 3.2 dB of A.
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
