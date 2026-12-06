/// @file svf.h
/// @brief `svf`: the state-variable filter, of one, two or four sections, whose design may be
/// replaced while it runs: the stage moves to the new one over a ramp.
///
/// A design set between calls is ramped to. Each of a section's five numbers moves linearly from
/// its value now to the new design's over that design's `ramp_frames`, computed from the goal and
/// the frames left and never accumulated, so the ramp's last frame applies the new design
/// exactly and the output does not depend on how the frames were cut into calls. A frame of a
/// ramp derives its own `a1` and `a2`, one division a section; a stage that is not ramping
/// divides nothing, and the audio path calls no function of the maths library. Smoothing a
/// redesign is this stage's, as ramping a level is `gain`'s; `biquad` keeps its step. It is a
/// smoother and not a sweep: a sweep is a series of designs its caller sets, each exact. It
/// assumes that `in` and `out` are one buffer or do not overlap, that `set_design()` is called
/// between calls of `run`, and that the host's flush-to-zero setting is the one the build states.
///
/// | Contract    |                                                                             |
/// |-------------|-----------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out                                                    |
/// | Ratio       | 1:1, in place, input group 1                                                |
/// | Configured  | an `svf_design<S, Sections>`, held by value; `set_design()` between calls   |
/// | State       | the design it is at or going to, a frame's change of each number, the lower |
/// |             | end of `g` and `k`, `a1` and `a2` now, the frames of ramp left, and two     |
/// |             | values a section a channel                                                  |
/// | Rest        | at its design with no ramp running, by `reset`, not zero                    |
/// | Workspace   | none                                                                        |
/// | Ramp        | starts in the first call of at least one frame after the design's rows      |
/// |             | changed, from the numbers the last frame applied; 0 frames jumps, and so    |
/// |             | does a state whose numbers are not finite. A design that differs only in    |
/// |             | its `ramp_frames` starts nothing                                            |
/// | Its law     | linear in `g`, which is linear in frequency well below the rate and ahead   |
/// |             | of it toward half; linear in 1/Q, not in Q. A bell part way between two     |
/// |             | bells is a bell, not the one at a gain between; a shelf part way is not a   |
/// |             | shelf. A change of response is a blend of the mixes                         |
/// | Latency     | not exact: the design's `{nominal, deviation}`, the one it is going to      |
/// | Tail        | the design's exact and practical tails and its residue                      |
/// | Subnormals  | the host's, `CATENAE_FLUSH_TO_ZERO` on (the default) and checked at audit   |
/// |             | on each call; off, the states go down through the subnormals, slowly on     |
/// |             | some cores                                                                  |
/// | Formats     | float and double; q15, q31 and Q4.27 have the type and no `run` yet         |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add moves a     |
/// |             | frame's last bits, and a landed ramp still holds its design's own words     |
/// | Limits      | a float stage does not follow a signal far below a large one;               |
/// |             | a redesign has a transient; with an input no bound on the states under a    |
/// |             | moving design is claimed; a stage flushed mid-ramp needs its ramp's frames  |
/// |             | more than its tail; a non-finite input stays until `reset` (`sanitize`      |
/// |             | before the filter is the remedy)                                            |
///
/// Its requirements, @reqref{CAT-SVF-001} to @reqref{CAT-SVF-021}, are in `requirements/svf.sdoc`,
/// its limits @reqref{CAT-SVF-006}, @reqref{CAT-SVF-014}, @reqref{CAT-SVF-015} and
/// @reqref{CAT-SVF-017}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SVF_H
#define CATENAE_SVF_H

#include "catenae/compiler.h"
#include "catenae/detail/bits.h"
#include "catenae/detail/made.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/stage.h"
#include "catenae/svf_design.h"

CATENAE_BEGIN_NAMESPACE


/// `Sections` sections of the state-variable filter over a `port<S, Ch>`, from a design.
template <typename S, std::size_t Ch, std::size_t Sections = 1>
class svf : public one_to_one {
    static_assert(Ch >= 1, "catenae: an svf has at least one channel");

  public:
    using input_port  = port<S, Ch>;             ///< what it reads
    using output_port = port<S, Ch>;             ///< what it writes
    using design_type = svf_design<S, Sections>; ///< what it runs

  private:
    using value_type              = storage_t<S>;
    using word_type               = detail::svf_word_t<S>;
    using row_type                = detail::svf_row<word_type>;
    using pair_type               = detail::svf_pair<word_type>;
    static constexpr bool k_fixed = format_traits<S>::is_fixed_point;

  public:
    static constexpr bool is_in_place       = true;
    static constexpr bool has_exact_latency = false; ///< a recursion delays each frequency its own way

    /// Where the design and the filter have got to.
    struct state {
        std::array<row_type, Sections>                               goal;      ///< the design it is at or going to
        std::array<detail::svf_row<detail::svf_step_t<S>>, Sections> step;      ///< a frame's change of each
        std::array<pair_type, Sections>                              floor;     ///< the lower end of g and of k
        std::array<pair_type, Sections>                              derived;   ///< a1 and a2 now
        std::uint32_t                                                remaining; ///< frames of ramp left
        std::array<std::array<detail::svf_pair<detail::svf_state_t<S>>, Sections>, Ch> ic; ///< ic1 and ic2
    };

    using workspace = no_workspace; ///< nothing

    /// A filter running `design`.
    explicit constexpr svf(const design_type& design) noexcept
    : m_design(design) {}

    /// The stage of the design `design_type::make(spec)` makes, or the designer's status.
    /// Outside the audio path.
    static expected<svf, status> make(const svf_spec<S>& spec) noexcept {
        return detail::made<svf>(design_type::make(spec));
    }

    /// The design it runs, or is going to.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, ramped to from the next run() of at least one frame, over its own
    /// `ramp_frames`. Between calls only; it cannot fail.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// At the design, with no ramp running and nothing in the filter.
    void reset(state& st) const noexcept {
        st.goal      = m_design.rows();
        st.step      = {};
        st.floor     = {};
        st.derived   = m_design.derived();
        st.remaining = 0;
        st.ic        = {};
    }

    /// Every frame through the sections, ramping when the design has changed.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        static_assert(!k_fixed, "catenae: svf runs in float and double; its fixed-point kernel is not written yet");
        if constexpr (detail::k_audit_level) {
            detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
            detail::check_audit(detail::flush_to_zero_as_stated<value_type>(), check::flush_to_zero);
        }
        const std::size_t frames = in.size() / Ch;
        if (frames == 0) {
            return 0;
        }
        // A ramp starts here and nowhere else, so the numbers it starts from are ones a frame
        // applied: a design set and replaced before any frame ran is never ramped from.
        if (!detail::same_bits(st.goal, m_design.rows())) {
            start(st);
        }
        const value_type* const from  = in.data();
        value_type* const       to    = out.data();
        std::size_t             frame = 0;
        for (; frame < frames && st.remaining > 0; ++frame) {
            --st.remaining;
            std::array<row_type, Sections> rows{};
            for (std::size_t s = 0; s < Sections; ++s) {
                rows[s] = detail::svf_ramp_row(st.goal[s], st.step[s], st.floor[s], st.remaining);
                // The last frame's a1 and a2 are the design's own, copied: a stage that has
                // landed holds the words of one that never moved, whatever the caller's flags.
                st.derived[s] = st.remaining == 0 ? m_design.derived()[s] : detail::svf_derived(rows[s][0], rows[s][1]);
            }
            for (std::size_t c = 0; c < Ch; ++c) {
                value_type v = from[frame * Ch + c];
                for (std::size_t s = 0; s < Sections; ++s) {
                    v = detail::svf_frame(rows[s], st.derived[s], st.ic[c][s], v);
                }
                to[frame * Ch + c] = v;
            }
        }
        if (frame < frames) {
            steady(st, from + frame * Ch, to + frame * Ch, frames - frame);
        }
        return frames;
    }

    /// The design's `{nominal, deviation}`.
    stage_latency latency() const noexcept {
        return m_design.latency();
    }

    /// The design's exact tail.
    std::size_t tail_frames() const noexcept {
        return m_design.tail_frames();
    }

    /// The design's practical tail.
    std::size_t practical_tail_frames() const noexcept {
        return m_design.practical_tail_frames();
    }

    /// The design's residue bound.
    float flush_residue() const noexcept {
        return m_design.flush_residue();
    }

  private:
    /// A ramp to the design from the numbers the last frame applied, or a jump: where the
    /// design's ramp is 0 frames, and where a number of the state is not finite, from which
    /// every frame of a ramp would not be either.
    void start(state& st) const noexcept {
        const std::uint32_t            ramp = m_design.ramp_frames();
        bool                           jump = ramp == 0;
        std::array<row_type, Sections> now{};
        for (std::size_t s = 0; s < Sections; ++s) {
            now[s] = detail::svf_ramp_row(st.goal[s], st.step[s], st.floor[s], st.remaining);
            for (const word_type word : now[s]) {
                jump = jump || !detail::svf_finite(word);
            }
        }
        st.goal = m_design.rows();
        if (jump) {
            st.derived   = m_design.derived();
            st.remaining = 0;
            return;
        }
        const auto count = static_cast<word_type>(ramp);
        for (std::size_t s = 0; s < Sections; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                st.step[s][j] = (st.goal[s][j] - now[s][j]) / count;
            }
            for (std::size_t j = 0; j < 2; ++j) {
                st.floor[s][j] = now[s][j] < st.goal[s][j] ? now[s][j] : st.goal[s][j];
            }
        }
        st.remaining = ramp;
    }

    /// `frames` frames at the state's own words, a channel at a time: the words and a channel's
    /// two values a section are locals for the block, which a store through `to` cannot reach.
    static void steady(state& st, const value_type* from, value_type* to, std::size_t frames) noexcept {
        const std::array<row_type, Sections>  rows    = st.goal;
        const std::array<pair_type, Sections> derived = st.derived;
        for (std::size_t c = 0; c < Ch; ++c) {
            std::array<pair_type, Sections> ic = st.ic[c];
            for (std::size_t f = 0; f < frames; ++f) {
                value_type v = from[f * Ch + c];
                for (std::size_t s = 0; s < Sections; ++s) {
                    v = detail::svf_frame(rows[s], derived[s], ic[s], v);
                }
                to[f * Ch + c] = v;
            }
            st.ic[c] = ic;
        }
    }

    design_type m_design;
};


template <typename S, std::size_t Ch, std::size_t Sections>
struct is_stage<svf<S, Ch, Sections>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_SVF_H
