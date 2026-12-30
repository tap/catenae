/// @file band_sum.h
/// @brief `band_sum`: the plain sum of bands that lie side by side, back to one port.
///
/// Output channel c is the sum of input channels `b * Ch + c`, added from band 0 up, as a crossover
/// writes its bands. Behind a `crossover` whose bands were left alone it gives that crossover's
/// input through an all-pass. It stands alone because recombining is optional: the bands side by side
/// are the chain without it. It is not a `mix` with a matrix of ones, which would hold the matrix
/// and its ramp: it has no gain and no design, and its configuration and its state are empty. The
/// order of the addition is promised, since a floating sum's last bits follow it. Joined to a
/// crossover of another count of bands it does not compile, in the chain's own words. It makes no
/// headroom: the bands of a full-scale input can sum past full scale, and a band turned up can
/// clip what reads the sum. In Q4.27 the sum is exact, in 64 bits, and saturates once. It assumes
/// that `in` and `out` do not overlap.
///
/// | Contract   |                                                                                          |
/// |------------|------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Bands * Ch>` in, `port<S, Ch>` out; not in place                                |
/// | Ratio      | 1:1, input group 1                                                                       |
/// | Configured | by its type alone                                                                        |
/// | State      | none; rests at zero                                                                      |
/// | Workspace  | none                                                                                     |
/// | The sum    | `((b0 + b1) + b2) + ...`, with no gain: in S, or in Q4.27 exactly and saturated once     |
/// | Latency    | 0, exact; no tail and no residue                                                         |
/// | Formats    | float, double and q4_27                                                                  |
/// | Limits     | makes no headroom                                                                        |
///
/// Its requirements, @reqref{CAT-BAND-SUM-001} to @reqref{CAT-BAND-SUM-006}, are in
/// `requirements/band_sum.sdoc`, its limit @reqref{CAT-BAND-SUM-006}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_BAND_SUM_H
#define CATENAE_BAND_SUM_H

#include "catenae/one_to_one.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// Whether the library sums bands in S: `float`, `double` and `q4_27`, whose 16 full scales hold a
    /// sum that passes 1.
    template <typename S>
    constexpr bool band_sum_has_format() noexcept {
        return std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q4_27>::value;
    }

} // namespace detail


/// The sum of `Bands` bands of `Ch` channels.
template <typename S, std::size_t Ch, std::size_t Bands>
class band_sum : public one_to_one_immediate {
    static_assert(is_sample_format<S>::value,
                  "catenae: a band sum's samples are float or double, or q4_27 in fixed point");
    static_assert(!is_sample_format<S>::value || detail::band_sum_has_format<S>(),
                  "catenae: a band sum in fixed point is Q4.27's: in a chain of q15 or q31, convert to q4_27 before "
                  "the bands and back after their sum");
    static_assert(Ch >= 1, "catenae: a band sum has a channel or more");
    static_assert(Bands >= 2, "catenae: a band sum has two bands or more");

    // float where S is no format, which is refused above: so that the refusal prints alone.
    using format_type             = std::conditional_t<is_sample_format<S>::value, S, float>;
    static constexpr bool k_fixed = format_traits<format_type>::is_fixed_point;
    using value_type              = storage_t<format_type>;
    using sum_type                = std::conditional_t<k_fixed, std::int64_t, value_type>; // exact in fixed point

  public:
    using input_port  = port<S, Bands * Ch>; ///< what it reads: band b's channel c at `b * Ch + c`
    using output_port = port<S, Ch>;         ///< what it writes

    static constexpr std::size_t bands         = Bands; ///< how many
    static constexpr bool        is_in_place   = false; ///< a frame in is Bands times as wide as a frame out
    static constexpr bool        rests_at_zero = true;

    struct state {}; ///< nothing

    using workspace = no_workspace; ///< nothing

    /// Every frame's sum.
    std::size_t run(state&, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        const std::size_t frames = in.size() / (Bands * Ch);
        if constexpr (detail::k_audit_level) {
            check_audit(out.size() >= frames * Ch, check::index_out_of_range);
        }
        const value_type* from = in.data();
        value_type*       to   = out.data();
        for (std::size_t f = 0; f < frames; ++f) {
            for (std::size_t c = 0; c < Ch; ++c) {
                sum_type sum = from[c];
                for (std::size_t b = 1; b < Bands; ++b) {
                    sum += from[b * Ch + c];
                }
                if constexpr (k_fixed) {
                    to[c] = clamp_sat<value_type>(sum);
                }
                else {
                    to[c] = sum;
                }
            }
            from += Bands * Ch;
            to += Ch;
        }
        return frames;
    }
};


template <typename S, std::size_t Ch, std::size_t Bands>
struct is_stage<band_sum<S, Ch, Bands>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_BAND_SUM_H
