/// @file freeze.h
/// @brief A stage over the library's line, written outside the library (guide: A line of your
/// own): a freeze, its input passed through until a host freezes it, and then the newest frames
/// its line holds played round as a loop, at any speed either way.
//
// Copyright 2026 Timothy Place
//
// Nothing here is a constant: the line's length is the design's, so its storage is the caller's,
// sized from backing_sizes() and bound at the chain's reset. The stage reads its line through
// catenae/line.h and names nothing of catenae::detail.

#ifndef CATENAE_EXAMPLES_FREEZE_H
#define CATENAE_EXAMPLES_FREEZE_H

#include <cmath>

#include "catenae/line.h"
#include "catenae/stage.h"

namespace example {

    // ANCHOR: design
    /// What a freeze is configured by: its longest loop, which sizes its line, the loop a freeze
    /// plays, how fast and which way, and whether it is frozen. A host sets a new one between calls.
    struct freeze_design {
        std::uint32_t longest_frames = 48000; ///< the longest loop; its line holds this many and 4 more
        std::uint32_t loop_frames    = 12000; ///< the frames a freeze plays round, held to [1, the longest]
        float         speed          = 1.0f;  ///< frames the loop moves a frame: 1 as written, 0.5 an
                                              ///< octave down, -1 backward
        bool frozen = false;                  ///< whether the input is held, and the loop played
    };
    // ANCHOR_END: design

    // ANCHOR: card
    /// A freeze: its input, frame for frame, until it is frozen; then the `loop_frames` frames
    /// before the newest its line holds, played round at `speed`.
    ///
    /// Not frozen, each frame is written into the line and leaves as it came. Frozen, nothing is
    /// written, the line holds what it held and the frame written next stays where it was, and a
    /// read point moves over the loop: it starts 1 frame behind the newest frame, Hermite's least,
    /// moves `speed` frames a frame, and wraps around the loop's two ends, as many turns as a
    /// speed longer than the loop takes it. Each frame out is the line read by Hermite's cubic at
    /// the point (Keys, "Cubic convolution interpolation for digital image processing", IEEE Trans.
    /// ASSP 29(6), 1981), so a speed of 0.5 plays the loop an octave down and twice as long. Every
    /// time it reads is held to the line its state holds, where it enters: the loop to the frames
    /// the line holds, and the point, each frame, to `line_least_frames` and `line_most_frames`, so
    /// a design longer than the line it was reset with, or a speed that is not a number, reads only
    /// frames the line holds.
    ///
    /// | Contract   |                                                                              |
    /// |------------|------------------------------------------------------------------------------|
    /// | Ports      | `port<float, Ch>` in and out                                                 |
    /// | Ratio      | 1:1, in place, input group 1 (frame-synchronous: no trail, no lead)          |
    /// | Configured | a `freeze_design`                                                            |
    /// | Backing    | `line_frames_for<hermite>(longest_frames + 1) x Ch` values, one `line`       |
    /// | State      | the line, the read point and whether it was frozen                           |
    /// | Workspace  | none                                                                         |
    /// | Latency    | nominal 0, not exact: frozen, its output is the loop                         |
    /// | Tail       | 0 frames; no residue                                                         |
    /// | Formats    | `float`                                                                      |
    /// | Limits     | the loop's seam; a speed past 1 folds; frozen, it never rests                |
    ///
    /// The loop's last frame and its first are neighbours where it wraps, and a read between them
    /// is a step where they differ; a loop of whole periods of a tone has none. A read moving at a
    /// speed s past 1 folds what the line holds above 0.5/s cycles a frame. Frozen after its
    /// input, it plays the loop until it is not frozen, and a flush, after a tail of 0 frames,
    /// writes nothing of it. The loop is the line's frames as they were written: a NaN or an
    /// infinity among them is in every turn of the loop.
    // ANCHOR_END: card
    // ANCHOR: stage
    template <std::size_t Ch>
    class freeze : public catenae::one_to_one {
        static_assert(Ch >= 1, "example: a freeze takes one channel or more");

      public:
        using input_port    = catenae::port<float, Ch>;
        using output_port   = catenae::port<float, Ch>;
        using design_type   = freeze_design;
        using backing_value = float;
        using workspace     = catenae::no_workspace;
        using line_type     = catenae::line<float, Ch>;

        static constexpr catenae::delay_read read = catenae::delay_read::hermite;

        static constexpr bool           is_in_place       = true;
        static constexpr bool           has_exact_latency = false; // frozen, its output is the loop
        static constexpr catenae::ratio exact_latency{0, 1};

        /// The line's view, the read point in frames behind the newest frame, and whether the last
        /// frame run was frozen. All zeros is "not yet reset".
        struct state {
            line_type     line;
            float         point;
            std::uint32_t frozen;
        };

        explicit constexpr freeze(const freeze_design& design) noexcept
        : m_design(design) {}

        constexpr const freeze_design& design() const noexcept {
            return m_design;
        }

        constexpr void set_design(const freeze_design& design) noexcept {
            m_design = design;
        }
        // ANCHOR_END: stage

        // ANCHOR: backing
        /// The values a line holds so that a read may stand `longest_frames + 1` frames behind its
        /// newest frame: the loop's whole span past Hermite's least.
        constexpr std::size_t backing_size() const noexcept {
            return line_type::values_for(catenae::line_frames_for<read>(m_design.longest_frames + 1u));
        }

        /// Binds and empties the line, not frozen.
        void reset(state& st, catenae::span<float> backing) const noexcept {
            st = state{};
            st.line.bind(backing, catenae::line_frames_for<read>(m_design.longest_frames + 1u));
        }
        // ANCHOR_END: backing

        // ANCHOR: run
        std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            // A kernel's copy of the line: its pointer and length stay in registers through the
            // loop, where a read through the state would load them again after every store.
            line_type ln = st.line;
            if (!m_design.frozen) {
                for (std::size_t f = 0; f < frames; ++f) {
                    static_cast<void>(ln.push(in.data() + (f * Ch)));
                    for (std::size_t c = 0; c < Ch; ++c) {
                        out[(f * Ch) + c] = in[(f * Ch) + c];
                    }
                }
                st.line.write = ln.write; // the one word a push changes, stored back
                st.frozen     = 0u;
                return frames;
            }
            // The two ends the line's own length allows, behind the newest frame it holds.
            const std::uint32_t least = catenae::line_least_frames<read>(0);
            const std::uint32_t most  = catenae::line_most_frames<read>(ln.length, 0);
            // The loop, held to what the line holds: a design set since may be longer.
            const std::uint32_t loop  = held_loop(m_design.loop_frames, most - least);
            const auto          span  = static_cast<float>(loop);
            const auto          first = static_cast<float>(least);
            float               p     = st.frozen != 0u ? st.point : first; // a freeze starts here
            const std::uint32_t from  = ln.before(ln.write);                // the newest frame
            for (std::size_t f = 0; f < frames; ++f) {
                p = held(p, least, most);
                // Whole frames held in integers too: past 2^24 a float may round above the line.
                const auto whole = static_cast<std::uint32_t>(p) < most ? static_cast<std::uint32_t>(p) : most;
                const auto r     = catenae::delay_weights<float, read>(whole, p - static_cast<float>(whole));
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[(f * Ch) + c] = ln.read(r, from, c);
                }
                // Forward in time is fewer frames behind: the point falls, and wraps at each end.
                p -= m_design.speed;
                if (p < first) {
                    p += span;
                }
                else if (p >= first + span) {
                    p -= span;
                }
                if (!(p >= first && p < first + span)) {
                    p = wrapped(p, first, span); // a speed past the loop's length: more than one turn
                }
            }
            st.point  = held(p, least, most);
            st.frozen = 1u;
            return frames;
        }
        // ANCHOR_END: run

        catenae::stage_latency latency() const noexcept {
            return {0.0f, static_cast<float>(m_design.longest_frames + 1u)};
        }

        std::size_t tail_frames() const noexcept {
            return 0;
        }

        std::size_t practical_tail_frames() const noexcept {
            return 0;
        }

        float flush_residue() const noexcept {
            return 0.0f;
        }

      private:
        // ANCHOR: hold
        /// A point held to [least, most]; one that is not a number is held to `least`.
        static float held(float p, std::uint32_t least, std::uint32_t most) noexcept {
            const auto lo = static_cast<float>(least);
            const auto hi = static_cast<float>(most);
            return p > lo ? (p < hi ? p : hi) : lo;
        }

        /// A point that one turn did not bring back, taken round the loop as many turns as it is
        /// past it, into [first, first + span); one that is not a number stays so, held where it enters.
        static float wrapped(float p, float first, float span) noexcept {
            float q = std::fmod(p - first, span);
            if (q < 0.0f) {
                q += span;
            }
            return q < span ? first + q : first; // q + span may round up to span
        }

        /// A loop held to [1, frames].
        static std::uint32_t held_loop(std::uint32_t loop, std::uint32_t frames) noexcept {
            return loop < 1u ? 1u : (loop > frames ? frames : loop);
        }
        // ANCHOR_END: hold

        freeze_design m_design;
    };

} // namespace example


namespace catenae {

    template <std::size_t Ch>
    struct is_stage<example::freeze<Ch>> : std::true_type {};

} // namespace catenae


namespace example {

    // ANCHOR: chain
    /// The example's freeze: stereo, a loop of a quarter second at 48 kHz, its longest a second.
    using freeze_t   = freeze<2>;
    using freezing_t = catenae::chain<freeze_t>;
    // ANCHOR_END: chain

} // namespace example


#endif // CATENAE_EXAMPLES_FREEZE_H
