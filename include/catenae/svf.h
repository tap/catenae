/// @file svf.h
/// @brief `svf`: the state-variable filter, of one, two or four sections, whose design may be
/// replaced while it runs: the stage moves to the new one over a ramp.
///
/// A design set between calls is ramped to. Each of a section's five numbers moves linearly from
/// its value now to the new design's over that design's `ramp_frames`, computed from the goal and
/// the frames left and never accumulated, so the ramp's last frame applies the new design exactly
/// and the output does not depend on how the frames were cut into calls. A ramp starts in the first
/// call of at least one frame after the design's rows changed, from the numbers the last frame
/// applied; a ramp of 0 frames jumps, and so does a state whose numbers are not finite, and a
/// design that differs only in its `ramp_frames` starts nothing. The law is linear in `g`, which is
/// linear in frequency well below the rate and ahead of it toward half, and in 1/Q, not in Q: a
/// bell part way between two bells is a bell, not the one at a gain between, and a shelf part way
/// is not a shelf. A frame of a ramp derives its own `a1` and `a2`, one division a section; a stage
/// that is not ramping divides nothing, and the audio path calls no function of the maths library.
/// `biquad` steps to a new design and `ramped_biquad` ramps the direct form's coefficients; this
/// stage ramps its own form's. It is a smoother and not a sweep: a sweep is a series of designs its
/// caller sets, each exact. A float stage does not follow a signal far below a large one; a
/// redesign has a transient, smaller over a longer ramp; with an input no bound on the states under
/// a moving design is claimed; a stage flushed mid-ramp needs its ramp's frames more than its tail;
/// and a non-finite input stays until `reset` (`sanitize` before the filter is the remedy). It
/// assumes that `in` and `out` are one buffer or do not overlap, that `set_design()` is called
/// between calls of `run`, and that the host's flush-to-zero setting is the one the build states,
/// `CATENAE_FLUSH_TO_ZERO`, on by default, which the audit level checks on each call; with it off,
/// the states go down through the subnormals, slowly on some cores. In q31 and Q4.27 the kernel
/// runs on 64-bit states, 24 bits below the sample's last, saturating at 180 full scales and a
/// joint between sections at 64, so the stage is a double model of its own words to its output's
/// rounding, a step settles on its own value and zero input on 0. In q15 it runs on 32-bit states,
/// 10 bits below, at 45 and 16: from each response's lowest corner it does the same, and below it a
/// step misses by a few of the sample's last bit and zero input rests within the residue the design
/// reports. The output saturates at the rail, and a saturated stage comes back to rest. Its words
/// are Q5.26, so against the ideal design its error is theirs, -76.6 dB of 1 at worst, at 1e-4 of
/// the rate and Q 100 (-80.2 in q15, at Q 30). A ramp's words follow the same law in integers, and
/// a frame's `a1` takes two Newton steps from the frame before's, dividing only where the divisor
/// jumps.
///
/// | Contract    |                                                                                                    |
/// |-------------|----------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out                                                                           |
/// | Ratio       | 1:1, in place, input group 1                                                                       |
/// | Configured  | an `svf_design<S, Sections>`, held by value; `set_design()` between calls                          |
/// | State       | the goal, the ramp's steps and floors, `a1` and `a2` now, the frames left; 2 values a section      |
/// | Rest        | at its design with no ramp running, by `reset`, not zero                                           |
/// | Workspace   | none                                                                                               |
/// | Ramp        | linear, each word `goal - step x frames left`, from the words the last frame applied; 0 jumps      |
/// | Latency     | not exact: the design's `{nominal, deviation}`, the one it is going to                             |
/// | Tail        | the design's exact and practical tails and its residue                                             |
/// | Subnormals  | the host's flush-to-zero setting as the build states it, checked at audit                          |
/// | Formats     | float and double; q31 and Q4.27 on 64-bit states saturating at 180; q15 on 32-bit ones, at 45      |
/// | Contraction | pinned with it off; under a caller's flags an FMA moves a frame's last bits, not a landed word     |
/// | Limits      | a float dead band; a transient; no bound with an input; mid-ramp; not finite; words; q15's corners |
///
/// Its requirements, @reqref{CAT-SVF-001} to @reqref{CAT-SVF-030}, are in `requirements/svf.sdoc`,
/// its limits @reqref{CAT-SVF-006}, @reqref{CAT-SVF-014}, @reqref{CAT-SVF-015}, @reqref{CAT-SVF-017},
/// @reqref{CAT-SVF-018}, @reqref{CAT-SVF-023} and @reqref{CAT-SVF-030}.
/// Its detailed design is [`design/svf.md`](../design/svf.html).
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
        std::array<detail::svf_ramp_memo<S>, Sections>               memo;      ///< what a ramp keeps beside its steps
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
        st.memo      = {};
        st.derived   = m_design.derived();
        st.remaining = 0;
        st.ic        = {};
    }

    /// Every frame through the sections, ramping when the design has changed.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        if constexpr (detail::k_audit_level) {
            detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
            if constexpr (!k_fixed) {
                detail::check_audit(detail::flush_to_zero_as_stated<value_type>(), check::flush_to_zero);
            }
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
                rows[s] = ramp_row(st, s);
                // The last frame's a1 and a2 are the design's own, copied: a stage that has
                // landed holds the words of one that never moved, whatever the caller's flags.
                st.derived[s] = st.remaining == 0 ? m_design.derived()[s] : derived_of(st, s, rows[s]);
            }
            for (std::size_t c = 0; c < Ch; ++c) {
                to[frame * Ch + c] = through(rows, st.derived, st.ic[c], from[frame * Ch + c]);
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
    using ic_type = std::array<detail::svf_pair<detail::svf_state_t<S>>, Sections>;

    /// Section `s`'s row with the state's frames of ramp left.
    static row_type ramp_row(const state& st, std::size_t s) noexcept {
        if constexpr (k_fixed) {
            return detail::svf_ramp_row(st.goal[s], st.step[s], st.remaining);
        }
        else {
            return detail::svf_ramp_row(st.goal[s], st.step[s], st.memo[s].floor, st.remaining);
        }
    }

    /// A ramp frame's `a1` and `a2` of section `s`'s row. In fixed point, two Newton steps from
    /// the frame before's `a1` where the divisor moved by at most 2^-8 of itself, else the
    /// quotient and one step; the divisor kept for the next frame.
    static pair_type derived_of(state& st, std::size_t s, const row_type& row) noexcept {
        if constexpr (k_fixed) {
            const std::uint64_t d      = detail::svf_divisor(row[0], row[1]);
            const std::uint64_t before = st.memo[s].divisor;
            const std::uint64_t moved  = d > before ? d - before : before - d;
            const auto          seed   = static_cast<std::uint32_t>(st.derived[s][0]);
            const std::uint32_t a1     = moved <= (before >> 8u) ? detail::svf_newton(detail::svf_newton(seed, d), d)
                                                                 : detail::svf_reciprocal(d);
            st.memo[s].divisor         = d;
            return {static_cast<std::int32_t>(a1), detail::svf_a2(row[0], a1)};
        }
        else {
            static_cast<void>(st);
            static_cast<void>(s);
            return detail::svf_derived(row[0], row[1]);
        }
    }

    /// One frame of one channel through the sections: in fixed point the sample taken into a
    /// state's format, each joint rounded and saturated at its limit, the output rounded and
    /// saturated to the sample.
    static value_type through(const std::array<row_type, Sections>&  rows,
                              const std::array<pair_type, Sections>& derived, ic_type& ic, value_type x) noexcept {
        if constexpr (k_fixed) {
            using state_type                    = detail::svf_state_t<S>;
            constexpr int                 below = detail::k_svf_below<S>;
            constexpr std::int64_t        most  = std::numeric_limits<value_type>::max();
            constexpr std::int64_t        least = std::numeric_limits<value_type>::min();
            constexpr std::int64_t        joint = detail::k_svf_joint_limit<state_type>;
            state_type                    v     = detail::shift_left(static_cast<state_type>(x), below);
            detail::svf_sum_t<state_type> sum{};
            for (std::size_t s = 0; s < Sections; ++s) {
                sum = detail::svf_frame(rows[s], derived[s], ic[s], v);
                if (s + 1 < Sections) {
                    v = static_cast<state_type>(sum.rounded(26, -joint, joint));
                }
            }
            return static_cast<value_type>(sum.rounded(26 + below, least, most));
        }
        else {
            value_type v = x;
            for (std::size_t s = 0; s < Sections; ++s) {
                v = detail::svf_frame(rows[s], derived[s], ic[s], v);
            }
            return v;
        }
    }

    /// A ramp to the design from the numbers the last frame applied, or a jump: where the
    /// design's ramp is 0 frames, and where a number of the state is not finite, from which
    /// every frame of a ramp would not be either.
    void start(state& st) const noexcept {
        const std::uint32_t            ramp = m_design.ramp_frames();
        bool                           jump = ramp == 0;
        std::array<row_type, Sections> now{};
        for (std::size_t s = 0; s < Sections; ++s) {
            now[s] = ramp_row(st, s);
            if constexpr (!k_fixed) {
                for (const word_type word : now[s]) {
                    jump = jump || !detail::svf_finite(word);
                }
            }
        }
        st.goal = m_design.rows();
        if (jump) {
            st.derived   = m_design.derived();
            st.remaining = 0;
            return;
        }
        for (std::size_t s = 0; s < Sections; ++s) {
            if constexpr (k_fixed) {
                for (std::size_t j = 0; j < 5; ++j) {
                    st.step[s][j] = detail::svf_ramp_step(now[s][j], st.goal[s][j], ramp);
                }
                st.memo[s].divisor = detail::svf_divisor(now[s][0], now[s][1]);
            }
            else {
                const auto count = static_cast<word_type>(ramp);
                for (std::size_t j = 0; j < 5; ++j) {
                    st.step[s][j] = (st.goal[s][j] - now[s][j]) / count;
                }
                for (std::size_t j = 0; j < 2; ++j) {
                    st.memo[s].floor[j] = now[s][j] < st.goal[s][j] ? now[s][j] : st.goal[s][j];
                }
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
            ic_type ic = st.ic[c];
            for (std::size_t f = 0; f < frames; ++f) {
                to[f * Ch + c] = through(rows, derived, ic, from[f * Ch + c]);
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
