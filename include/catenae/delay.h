/// @file delay.h
/// @brief `delay`: a fixed delay of exactly `Frames` frames, as a 1:1 stage.
///
/// A `delay<S, Ch, Frames>` writes each frame `Frames` frames after it arrives, and silence before
/// the first, through a circular line of `Frames` frames, one frame read and written for each
/// frame in. It is a copy, so every format is delayed bit for bit, and its latency is exact and a
/// constant of its type: a caller places one in an arm of a `parallel` aligned by hand, and
/// `oversample` places one to make its latency whole. `Frames` is from 1 to 2^32 - 1.
///
/// | Contract   |                                                                            |
/// |------------|----------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out                                                   |
/// | Ratio      | 1:1, in place, input group 1                                               |
/// | Configured | by `Frames`, a template argument: there is nothing else to configure       |
/// | State      | `Frames x Ch` values and a write index; at rest all zero (`rests_at_zero`) |
/// | Workspace  | none                                                                       |
/// | Latency    | exactly `Frames` frames, a constant of the type                            |
/// | Tail       | `Frames` frames, exactly; no residue                                       |
/// | Formats    | float, double, q15, q31, Q4.27: a copy, bit for bit                        |
/// | Limits     | `Frames` from 1 to 2^32 - 1                                                |
///
/// Its requirements, @reqref{CAT-DELAY-001} to @reqref{CAT-DELAY-003}, are in
/// `requirements/delay.sdoc`, its limit @reqref{CAT-DELAY-003}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DELAY_H
#define CATENAE_DELAY_H

#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// A `port<S, Ch>` delayed by exactly `Frames` frames.
template <typename S, std::size_t Ch, std::size_t Frames>
class delay : public one_to_one {
    static_assert(Frames >= 1 && Frames <= 0xFFFFFFFFu, "catenae: a delay is from 1 to 2^32 - 1 frames");

  public:
    using input_port  = port<S, Ch>; ///< what it reads
    using output_port = port<S, Ch>; ///< what it writes

  private:
    using value_type = storage_t<S>;

  public:
    static constexpr bool is_in_place       = true;
    static constexpr bool has_exact_latency = true;

    /// Exactly Frames frames.
    static constexpr ratio exact_latency{static_cast<std::uint32_t>(Frames), 1};
    static constexpr bool  rests_at_zero = true; ///< an empty line is silence

    /// The line and where the next frame is written.
    struct state {
        std::array<value_type, Frames * Ch> line;  ///< the last Frames frames, circular
        std::uint32_t                       write; ///< the frame the next input replaces
    };

    using workspace = no_workspace; ///< nothing

    /// Each frame out is the one Frames before it in.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        const std::size_t frames = in.size() / Ch;
        std::size_t       at     = st.write;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            for (std::size_t c = 0; c < Ch; ++c) {
                const value_type arriving = in[frame * Ch + c]; // read first: out may be in
                out[frame * Ch + c]       = st.line[at * Ch + c];
                st.line[at * Ch + c]      = arriving;
            }
            at = at + 1 == Frames ? 0 : at + 1;
        }
        st.write = static_cast<std::uint32_t>(at);
        return frames;
    }

    /// Frames, exactly.
    stage_latency latency() const noexcept {
        return {static_cast<float>(Frames), 0.0f};
    }

    /// Frames: the line empties.
    std::size_t tail_frames() const noexcept {
        return Frames;
    }

    /// Frames.
    std::size_t practical_tail_frames() const noexcept {
        return Frames;
    }

    /// None: a copy leaves nothing behind.
    float flush_residue() const noexcept {
        return 0.0f;
    }
};


template <typename S, std::size_t Ch, std::size_t Frames>
struct is_stage<delay<S, Ch, Frames>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_DELAY_H
