// Copyright 2026 Timothy Place

/// @file band_sum.h
/// @brief The band sum: the plain sum of a crossover's bands, back to one port.
///
/// Throwaway (docs/sketches/multiband). `band_sum<S, Ch, Bands>` reads a `port<S, Bands * Ch>`, band
/// b's channel c its channel `b * Ch + c` as `crossover` writes them, and writes a `port<S, Ch>`:
/// each output channel the sum of that channel of every band, added from the lowest band up, in S.
/// Behind a `crossover` whose bands were left alone it gives that crossover's all-pass, since the
/// tree's bands are in phase (crossover.h). It has no design, no memory and no latency.
///
/// | Contract |                                                                                        |
/// |----------|----------------------------------------------------------------------------------------|
/// | Ports    | `port<S, Bands * Ch>` in, `port<S, Ch>` out; not in place                              |
/// | Formats  | `float` and `double`                                                                   |
/// | The sum  | from band 0 up, `((b0 + b1) + b2) + ...`, with no gain                                 |
/// | Rest     | at zero; immediate: no latency, no tail, no residue                                    |
/// | Limits   | no headroom is made: the bands of a full-scale input can sum past full scale           |

#ifndef SKETCH_BAND_SUM_H
#define SKETCH_BAND_SUM_H

#include "catenae/one_to_one.h"
#include "catenae/stage.h"

namespace sketch {


    /// The sum of Bands bands of Ch channels.
    template <typename S, std::size_t Ch, std::size_t Bands>
    class band_sum : public catenae::one_to_one_immediate {
        static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                      "sketch: a band sum is float's or double's");
        static_assert(Ch >= 1, "sketch: a band sum has a channel or more");
        static_assert(Bands >= 2, "sketch: a band sum has two bands or more");

      public:
        using input_port  = catenae::port<S, Bands * Ch>; ///< what it reads: band b's channel c at b * Ch + c
        using output_port = catenae::port<S, Ch>;         ///< what it writes

        static constexpr std::size_t bands         = Bands; ///< how many
        static constexpr bool        is_in_place   = false; ///< it reads Bands frames for each it writes
        static constexpr bool        rests_at_zero = true;  ///< it remembers nothing

        struct state {}; ///< nothing

        using workspace = catenae::no_workspace; ///< nothing

        /// Every frame's sum.
        std::size_t run(state&, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            const std::size_t frames = in.size() / (Bands * Ch);
            if constexpr (catenae::detail::k_audit_level) {
                catenae::check_audit(out.size() >= frames * Ch, catenae::check::index_out_of_range);
            }
            const S* from = in.data();
            S*       to   = out.data();
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    S sum = from[c];
                    for (std::size_t b = 1; b < Bands; ++b) {
                        sum += from[b * Ch + c];
                    }
                    to[c] = sum;
                }
                from += Bands * Ch;
                to += Ch;
            }
            return frames;
        }
    };


} // namespace sketch

namespace catenae {

    template <typename S, std::size_t Ch, std::size_t Bands>
    struct is_stage<sketch::band_sum<S, Ch, Bands>> : std::true_type {};

} // namespace catenae

#endif // SKETCH_BAND_SUM_H
