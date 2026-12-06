/// @file interleave.h
/// @brief `deinterleave` and `interleave`: the 1:1 stages between the two layouts.
///
/// The native layout is interleaved, and a planar region inside a chain has one of these at each
/// end. `deinterleave<S, Ch>` reads interleaved frames and writes `Ch` planes, and
/// `interleave<S, Ch>` the reverse: interleaved value f x Ch + c is planar channel c's value f.
/// Each is a copy, bit for bit in every format, and is configured by its template arguments alone.
///
/// | Contract   |                                                                                            |
/// |------------|--------------------------------------------------------------------------------------------|
/// | Ports      | deinterleave: `port<S, Ch>` in, `port<S, Ch, layout::planar>` out; interleave: the reverse |
/// | Ratio      | 1:1, input group 1; not in place, the two ports differ                                     |
/// | Configured | by nothing: the template arguments are all there is                                        |
/// | State      | none (`rests_at_zero`)                                                                     |
/// | Workspace  | none                                                                                       |
/// | Latency    | exactly 0                                                                                  |
/// | Tail       | 0 frames                                                                                   |
/// | Formats    | float, double, q15, q31, Q4.27: a copy, bit for bit                                        |
///
/// Its requirement, @reqref{CAT-LAYOUT-001}, is in `requirements/interleave.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_INTERLEAVE_H
#define CATENAE_INTERLEAVE_H

#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// Interleaved frames to Ch planes.
template <typename S, std::size_t Ch>
class deinterleave : public one_to_one_immediate {
  public:
    using input_port                    = port<S, Ch>;                 ///< interleaved
    using output_port                   = port<S, Ch, layout::planar>; ///< planar
    static constexpr bool is_in_place   = false;
    static constexpr bool rests_at_zero = true; ///< it remembers nothing

    /// Nothing.
    struct state {};

    using workspace = no_workspace; ///< nothing

    /// Value f x Ch + c to channel c's value f.
    std::size_t run(state&, workspace&, typename input_port::input_view in,
                    typename output_port::output_view out) const noexcept {
        const std::size_t frames = in.size() / Ch;
        for (std::size_t c = 0; c < Ch; ++c) {
            for (std::size_t frame = 0; frame < frames; ++frame) {
                out[c][frame] = in[frame * Ch + c];
            }
        }
        return frames;
    }
};


/// Ch planes to interleaved frames.
template <typename S, std::size_t Ch>
class interleave : public one_to_one_immediate {
  public:
    using input_port                    = port<S, Ch, layout::planar>; ///< planar
    using output_port                   = port<S, Ch>;                 ///< interleaved
    static constexpr bool is_in_place   = false;
    static constexpr bool rests_at_zero = true; ///< it remembers nothing

    /// Nothing.
    struct state {};

    using workspace = no_workspace; ///< nothing

    /// Channel c's value f to value f x Ch + c.
    std::size_t run(state&, workspace&, typename input_port::input_view in,
                    typename output_port::output_view out) const noexcept {
        const std::size_t frames = in[0].size();
        for (std::size_t c = 0; c < Ch; ++c) {
            for (std::size_t frame = 0; frame < frames; ++frame) {
                out[frame * Ch + c] = in[c][frame];
            }
        }
        return frames;
    }
};


template <typename S, std::size_t Ch>
struct is_stage<deinterleave<S, Ch>> : std::true_type {};

template <typename S, std::size_t Ch>
struct is_stage<interleave<S, Ch>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_INTERLEAVE_H
