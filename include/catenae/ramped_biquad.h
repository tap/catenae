/// @file ramped_biquad.h
/// @brief `ramped_biquad`: a cascade of biquad sections whose coefficients ramp when its filter
/// changes, so a redesign does not click; `ramped_butterworth` is the cascade of an even order.
///
/// A `ramped_biquad_design<S, Sections>` holds a filter, a `biquad_design`, and a ramp of R frames.
/// At rest the stage is `biquad` of that filter, bit for bit. A design with another filter, set
/// between calls, starts a linear ramp of every coefficient of every section from the rows applied
/// now to the new filter's: each frame's rows are computed from the goal, not accumulated, so the
/// R-th frame runs the new filter's rows exactly and the stage is `biquad` of it from there on;
/// R = 0 jumps, as `biquad` does but for a fixed-point history's level, below. A filter set while
/// a ramp runs starts another from where the rows are, so a new filter each call moves the rows a
/// fraction of the way each time; a length set shorter than what a running ramp has left gives its
/// rest the new length, so no ramp outlasts the length the design holds. Every frame's rows lie on
/// the straight line between two stable filters' and so, in exact arithmetic, are a stable
/// filter's themselves; each is rounded, and between the battery's designs it stays one. They are
/// not a design's: halfway between two low-passes is no low-pass, and its resonance can stand above
/// either's. The ramp makes a redesign quiet; it does not make a filter that sweeps.
///
/// It is in every format `biquad` is. A fixed-point design's output is its last joint times 2^k,
/// k its own gain shift, so a ramp runs at the larger of the two shifts: the other filter's last
/// numerator is divided down to it, and the last joint's history is taken to the shift of the
/// rows that read it where the ramp starts and where it ends, so the output keeps its level; at a
/// length of 0 that is the whole of the jump, where `biquad`'s keeps the history as it is. Its rows
/// are integers computed from the goal, the steps 30 bits finer than the rows, and its histories
/// direct form I's, the signal's own past, so a constant through a ramp between filters of unity
/// gain at DC is all but left alone. Between filters a listener would call an adjustment of each
/// other the battery's joints stay inside their word; between unlike ones a joint can leave it,
/// wrapped or clamped as `biquad_overflow` chooses, and the output can stay wrong until a reset.
///
/// | Contract    |                                                                                                  |
/// |-------------|--------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out                                                                         |
/// | Ratio       | 1:1, in place, input group 1                                                                     |
/// | Configured  | a `ramped_biquad_design<S, Sections>`: a filter and a ramp length; `set_design()` between calls  |
/// | State       | the rows applied now, their goal and their steps; the frames left; fixed, the gain shift of the  |
/// |             | rows and of the goal; each channel's histories                                                   |
/// | Rest        | at its filter with no ramp running and the histories empty, by `reset`, not zero                 |
/// | Workspace   | none                                                                                             |
/// | Arithmetic  | `biquad`'s in S: a ramp's frames one at a time, the rest in blocks                               |
/// | Ramp        | linear, each row `goal - step x frames left`, one count for every coefficient; fixed, in         |
/// |             | integers at the larger gain shift, the last joint's history taken to it and back                 |
/// | Overflow    | fixed: `biquad`'s, `unchecked` or `saturates`, at the joints and where a history is taken up     |
/// | Latency     | not exact: the filter's `{nominal, deviation}`, the new filter's from the moment it is set       |
/// | Tail        | the filter's exact and practical tails, each plus the ramp's length; the filter's residue bound  |
/// | Subnormals  | `biquad`'s: the host's flush-to-zero setting as the build states it, checked at audit            |
/// | Formats     | float, double, q15, q31 and Q4.27                                                                |
/// | Contraction | floating, pinned with it off; under a caller's flags a fused multiply-add can move a ramp's rows |
/// |             | by an ULP                                                                                        |
/// | Cost        | at rest `biquad`'s and a look at the rows and the count a call; a ramp's frame adds a multiply   |
/// |             | and a subtraction a coefficient, whatever the channel count, and in fixed point a shift          |
/// | Limits      | a transient that is smaller, not none; rows between two filters that are no design and can be    |
/// |             | louder than either; stability while they move, not proven; a non-finite input, as `biquad`;      |
/// |             | two filters' coefficients further apart than S's largest value, whose ramp is not finite; fixed, |
/// |             | a constant left by a few LSB of q31; adjustments inside the word as measured, and between unlike |
/// |             | filters a joint past it, which can leave the output wrong until a reset                          |
///
/// Its requirements, @reqref{CAT-RAMPED-BIQUAD-001} to @reqref{CAT-RAMPED-BIQUAD-013} and
/// @reqref{CAT-RAMPED-BIQUAD-015} to @reqref{CAT-RAMPED-BIQUAD-020}, are in
/// `requirements/ramped_biquad.sdoc`, its limits @reqref{CAT-RAMPED-BIQUAD-011} to
/// @reqref{CAT-RAMPED-BIQUAD-013}, @reqref{CAT-RAMPED-BIQUAD-015} and @reqref{CAT-RAMPED-BIQUAD-018}
/// to @reqref{CAT-RAMPED-BIQUAD-020}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_RAMPED_BIQUAD_H
#define CATENAE_RAMPED_BIQUAD_H

#include "catenae/biquad.h"
#include "catenae/detail/with.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// What a ramped biquad is configured with: the filter it runs and how long a change of filter
/// takes. An aggregate, `{filter, ramp_frames}`, and what `ramped_biquad<S, Ch, Sections>::design()`
/// returns and `set_design()` takes, whatever the channel count: an equaliser's band in a `mailbox`.
template <typename S, std::size_t Sections = 1>
struct ramped_biquad_design {
    using filter_type = biquad_design<S, Sections>; ///< the sections and the numbers they report

    filter_type   filter;      ///< the filter it runs, or is ramping to
    std::uint32_t ramp_frames; ///< the frames a change of filter is spread over; 0 jumps

    /// One section from the cookbook with a ramp of `frames`, or the designer's status. Outside
    /// the audio path.
    static expected<ramped_biquad_design, status> make(const biquad_spec& spec, std::uint32_t frames) noexcept {
        const expected<filter_type, status> designed = filter_type::make(spec);
        if (!designed) {
            return unexpected(designed.error());
        }
        return ramped_biquad_design{*designed, frames};
    }

    /// A copy with this `filter`.
    constexpr ramped_biquad_design with_filter(const filter_type& value) const noexcept {
        return detail::with(*this, &ramped_biquad_design::filter, value);
    }

    /// A copy with this `ramp_frames`.
    constexpr ramped_biquad_design with_ramp_frames(std::uint32_t value) const noexcept {
        return detail::with(*this, &ramped_biquad_design::ramp_frames, value);
    }
};


namespace detail {

    /// What a floating ramped cascade keeps: the rows applied now, their goal and their steps,
    /// the frames of ramp left, and each channel's histories.
    template <typename S, std::size_t Ch, std::size_t Sections, bool Fixed = format_traits<S>::is_fixed_point>
    struct ramped_biquad_state {
        using table_type = typename biquad_design<S, Sections>::table_type; ///< every section's row

        table_type                                  current;   ///< the rows applied to the last frame
        table_type                                  goal;      ///< the rows being ramped to
        table_type                                  step;      ///< per frame, while a ramp runs
        std::uint32_t                               remaining; ///< frames of ramp left
        std::array<storage_t<S>, Ch * 2 * Sections> z;         ///< per channel z1 then z2 of each section
    };

    /// What a fixed-point ramped cascade keeps: the rows as Q2.30 integers at a gain shift the
    /// state holds, and steps of Q2.60, a row's 30 fraction bits and 30 more.
    template <typename S, std::size_t Ch, std::size_t Sections>
    struct ramped_biquad_state<S, Ch, Sections, true> {
        using table_type = typename biquad_design<S, Sections>::table_type;   ///< every section's row
        using joint      = typename iir_ladder<storage_t<S>>::joint;          ///< one value of a history
        using step_type  = std::array<std::array<std::int64_t, 5>, Sections>; ///< a step per coefficient

        table_type                                       current;    ///< the rows applied to the last frame, at `shift`
        table_type                                       goal;       ///< the filter's rows, as its design holds them
        step_type                                        step;       ///< per frame, toward the goal at `shift`
        std::uint32_t                                    remaining;  ///< frames of ramp left
        std::int32_t                                     shift;      ///< the gain shift of `current` and the last joint
        std::int32_t                                     goal_shift; ///< the goal's gain shift
        std::array<joint, Ch * k_fixed_joints<Sections>> z; ///< per channel the joints, then their previous values
    };

} // namespace detail


/// A cascade of `Sections` biquads over a `port<S, Ch>`, its coefficients ramped when its filter
/// changes.
template <typename S, std::size_t Ch, std::size_t Sections = 1, biquad_overflow Overflow = biquad_overflow::unchecked>
class ramped_biquad : public one_to_one {
    static_assert(Ch >= 1, "catenae: a biquad has at least one channel");
    static_assert(format_traits<S>::is_fixed_point || Overflow == biquad_overflow::unchecked,
                  "catenae: a float or double biquad has no word to saturate; biquad_overflow::saturates is fixed "
                  "point's");

  public:
    using input_port  = port<S, Ch>;                       ///< what it reads
    using output_port = port<S, Ch>;                       ///< what it writes
    using design_type = ramped_biquad_design<S, Sections>; ///< what it is configured with
    using filter_type = typename design_type::filter_type; ///< the filter a design holds
    using table_type  = typename filter_type::table_type;  ///< every section's row, in order

  private:
    using value_type                   = storage_t<S>;
    using coefficient_type             = typename filter_type::coefficient_type;
    static constexpr bool k_fixed      = format_traits<S>::is_fixed_point;
    static constexpr bool k_saturating = Overflow == biquad_overflow::saturates;

  public:
    static constexpr bool is_in_place       = true;
    static constexpr bool has_exact_latency = false; ///< a recursion delays each frequency its own way

    /// Where the ramp has got to, and every channel's history: in fixed point also the gain shift
    /// the rows and the last joint's history are at, and the goal's.
    using state = detail::ramped_biquad_state<S, Ch, Sections>;

    using workspace = no_workspace; ///< nothing

    /// A cascade running `filter`, which ramps over `ramp_frames` frames when it is changed.
    constexpr ramped_biquad(const filter_type& filter, std::uint32_t ramp_frames) noexcept
    : m_design{filter, ramp_frames} {}

    /// A cascade running a design's filter with its ramp.
    explicit constexpr ramped_biquad(const design_type& design) noexcept
    : m_design(design) {}

    /// The stage of the design `design_type::make(spec, ramp_frames)` makes, one section from the
    /// cookbook, or the designer's status. Outside the audio path.
    static expected<ramped_biquad, status> make(const biquad_spec& spec, std::uint32_t ramp_frames) noexcept {
        return detail::made<ramped_biquad>(design_type::make(spec, ramp_frames));
    }

    /// The filter and the ramp's length, as configured.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design: its filter is ramped to from the next run(), over its ramp's length, and a
    /// running ramp with more frames left than that length runs its rest over it. Between calls
    /// only; it cannot fail.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// The configured filter.
    constexpr const filter_type& filter() const noexcept {
        return m_design.filter;
    }

    /// The ramp's length in frames.
    constexpr std::uint32_t ramp_frames() const noexcept {
        return m_design.ramp_frames;
    }

    /// At the configured filter, with no ramp running and the histories empty.
    void reset(state& st) const noexcept {
        st.current   = m_design.filter.table();
        st.goal      = m_design.filter.table();
        st.step      = {};
        st.remaining = 0;
        if constexpr (k_fixed) {
            st.shift      = m_design.filter.gain_shift();
            st.goal_shift = m_design.filter.gain_shift();
        }
        st.z = {};
    }

    /// Every frame through the sections, their rows ramping when the filter has changed.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        if constexpr (detail::k_audit_level) {
            detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
            if constexpr (!k_fixed) {
                detail::check_audit(detail::flush_to_zero_as_stated<value_type>(), check::flush_to_zero);
            }
        }
        const table_type& rows = m_design.filter.table();
        const int         k    = m_design.filter.gain_shift();
        // A new filter starts a ramp from where the rows are. So does a length shorter than what
        // a running ramp has left: its rest takes the new length, or jumps at 0, and no ramp is
        // left more frames than the length the tail is reported from.
        if (!same_rows(st.goal, rows) || !same_shift(st, k) || st.remaining > m_design.ramp_frames) {
            start(st, rows, k);
        }
        const std::size_t frames  = in.size() / Ch;
        const std::size_t ramping = frames < st.remaining ? frames : st.remaining;
        if (ramping > 0) {
            ramp(st, in.data(), ramping, out.data());
        }
        // The rest is at the filter: `biquad`'s block kernel, on the histories the ramp left.
        if constexpr (k_fixed) {
            detail::biquad_fixed_block<value_type, Sections, Ch, k_saturating>(
                rows, k, st.z.data(), in.data() + ramping * Ch, frames - ramping, out.data() + ramping * Ch);
        }
        else {
            detail::biquad_cascade_block<value_type, Sections, Ch>(rows, st.z.data(), in.data() + ramping * Ch,
                                                                   frames - ramping, out.data() + ramping * Ch);
        }
        return frames;
    }

    /// The filter's `{nominal, deviation}`.
    stage_latency latency() const noexcept {
        return m_design.filter.latency();
    }

    /// The filter's exact tail and the ramp's length: a ramp that is running ends within the
    /// length configured, run() shortening one that has more left, and the filter's tail holds
    /// from any history.
    std::size_t tail_frames() const noexcept {
        return m_design.filter.tail_frames() + m_design.ramp_frames;
    }

    /// The filter's practical tail and the ramp's length.
    std::size_t practical_tail_frames() const noexcept {
        return m_design.filter.practical_tail_frames() + m_design.ramp_frames;
    }

    /// The filter's residue bound.
    float flush_residue() const noexcept {
        return m_design.filter.flush_residue();
    }

  private:
    using joint = typename detail::biquad_history<S>::type;

    /// Whether two tables hold the same rows, bit for bit: every coefficient read into an integer
    /// (DEV-006) and the differences gathered. Not one comparison of the tables' bytes, which is
    /// a call into the C library, and on a target whose library compares a byte at a time that
    /// call costs as much as the frames of a call at rest.
    static bool same_rows(const table_type& a, const table_type& b) noexcept {
        using bits_type =
            std::conditional_t<sizeof(coefficient_type) == sizeof(std::uint32_t), std::uint32_t, std::uint64_t>;
        static_assert(sizeof(bits_type) == sizeof(coefficient_type), "catenae: a coefficient is 32 or 64 bits");
        bits_type differing = 0;
        for (std::size_t s = 0; s < Sections; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                bits_type x = 0;
                bits_type y = 0;
                std::memcpy(&x, &a[s][j], sizeof x);
                std::memcpy(&y, &b[s][j], sizeof y);
                differing |= x ^ y;
            }
        }
        return differing == 0;
    }

    /// Whether the state's goal is at gain shift k: always, in floating point.
    static bool same_shift(const state& st, int k) noexcept {
        if constexpr (k_fixed) {
            return st.goal_shift == k;
        }
        else {
            static_cast<void>(st);
            static_cast<void>(k);
            return true;
        }
    }

    /// A ramp from the rows applied now to `rows`, at gain shift `k` in fixed point, over the
    /// design's length; at a length of 0, the jump to them.
    void start(state& st, const table_type& rows, int k) const noexcept {
        const std::uint32_t length = m_design.ramp_frames;
        st.goal                    = rows;
        if constexpr (k_fixed) {
            st.goal_shift = k;
            if (length == 0) {
                rescale_last(st, st.shift - k);
                st.current   = rows;
                st.shift     = k;
                st.remaining = 0;
                return;
            }
            // The ramp runs at the larger shift: the rows applied now are taken there, and so is
            // the last joint's history, and the goal is ramped to as it is there.
            if (k > st.shift) {
                at_shift(st.current, k - st.shift);
                rescale_last(st, st.shift - k);
                st.shift = k;
            }
            table_type target = rows;
            at_shift(target, st.shift - k);
            for (std::size_t s = 0; s < Sections; ++s) {
                for (std::size_t j = 0; j < 5; ++j) {
                    const std::int64_t difference = std::int64_t{target[s][j]} - std::int64_t{st.current[s][j]};
                    st.step[s][j] = detail::shift_left(difference, 30) / static_cast<std::int64_t>(length);
                }
            }
        }
        else {
            static_cast<void>(k);
            if (length == 0) {
                st.current   = rows;
                st.remaining = 0;
                return;
            }
            const value_type frames = static_cast<value_type>(length);
            for (std::size_t s = 0; s < Sections; ++s) {
                for (std::size_t j = 0; j < 5; ++j) {
                    st.step[s][j] = (rows[s][j] - st.current[s][j]) / frames;
                }
            }
        }
        st.remaining = length;
    }

    /// `n` frames of a ramp that has at least `n` left: each frame's rows from the goal, the
    /// goal less as many steps as there are frames left, then every channel through them by the
    /// per-frame kernel. The rows of the last frame are left in the state, where another ramp
    /// starts from; a ramp that ends here leaves the goal's.
    static void ramp(state& st, const value_type* in, std::size_t n, value_type* out) noexcept {
        if constexpr (k_fixed) {
            ramp_fixed(st, in, n, out);
        }
        else {
            table_type    rows = st.current;
            std::uint32_t left = st.remaining;
            for (std::size_t f = 0; f < n; ++f) {
                --left;
                const value_type to_go = static_cast<value_type>(left);
                for (std::size_t s = 0; s < Sections; ++s) {
                    for (std::size_t j = 0; j < 5; ++j) {
                        rows[s][j] = st.goal[s][j] - st.step[s][j] * to_go;
                    }
                }
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[f * Ch + c] = detail::biquad_cascade_frame<value_type, Sections>(
                        rows, st.z.data() + c * 2 * Sections, in[f * Ch + c]);
                }
            }
            st.remaining = left;
            st.current   = left == 0 ? st.goal : rows;
        }
    }

    /// The same in fixed point: the goal is taken to the ramp's shift for the ramp, and the ramp's
    /// last frame runs the goal's own rows at its own shift, the last joint's history taken there
    /// first.
    static void ramp_fixed(state& st, const value_type* in, std::size_t n, value_type* out) noexcept {
        table_type    rows   = st.current;
        table_type    target = st.goal;
        std::uint32_t left   = st.remaining;
        at_shift(target, st.shift - st.goal_shift);
        for (std::size_t f = 0; f < n; ++f) {
            --left;
            if (left == 0) {
                rescale_last(st, st.shift - st.goal_shift);
                st.shift = st.goal_shift;
                rows     = st.goal;
            }
            else {
                toward(rows, target, st.step, left);
            }
            for (std::size_t c = 0; c < Ch; ++c) {
                out[f * Ch + c] = detail::biquad_fixed_frame<value_type, Sections, k_saturating>(
                    rows, st.shift, st.z.data() + c * detail::k_fixed_joints<Sections>, in[f * Ch + c]);
            }
        }
        st.remaining = left;
        st.current   = rows;
    }

    /// Fixed point: each row `target - floor(step x left / 2^30)`, between the rows the ramp
    /// started from and the target, so a Q2.30 integer.
    template <typename Steps>
    static void toward(table_type& rows, const table_type& target, const Steps& step, std::uint32_t left) noexcept {
        const auto to_go = static_cast<std::int64_t>(left);
        for (std::size_t s = 0; s < Sections; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                const std::int64_t back = detail::shift_right(step[s][j] * to_go, 30);
                rows[s][j]              = narrow<std::int32_t>(std::int64_t{target[s][j]} - back);
            }
        }
    }

    /// The same filter at a gain shift `by` larger: the last section's numerator divided by 2^by,
    /// rounded half up. Fixed point.
    static void at_shift(table_type& rows, int by) noexcept {
        if (by == 0) {
            return;
        }
        for (std::size_t j = 0; j < 3; ++j) {
            const std::int64_t c = rows[Sections - 1][j];
            rows[Sections - 1][j] =
                narrow<std::int32_t>(detail::shift_right(c + detail::shift_left(std::int64_t{1}, by - 1), by));
        }
    }

    /// Every channel's last joint and its previous value times 2^by, by from -3 to 3: below 0
    /// toward zero, as a section rounds; above, wrapped or clamped as a section's sum. Fixed point.
    static void rescale_last(state& st, int by) noexcept {
        if (by == 0) {
            return;
        }
        constexpr std::size_t k_joints = detail::k_fixed_joints<Sections>;
        for (std::size_t c = 0; c < Ch; ++c) {
            joint* const j      = st.z.data() + c * k_joints;
            j[Sections]         = by < 0 ? scaled_down(j[Sections], -by) : scaled_up(j[Sections], by);
            j[2 * Sections + 1] = by < 0 ? scaled_down(j[2 * Sections + 1], -by) : scaled_up(j[2 * Sections + 1], by);
        }
    }

    /// v / 2^by toward zero.
    static joint scaled_down(joint v, int by) noexcept {
        return narrow<joint>(detail::shift_toward_zero(std::int64_t{v}, by));
    }

    /// v x 2^by in the joint's word: wrapped modulo the word, or clamped to it when the stage
    /// saturates.
    static joint scaled_up(joint v, int by) noexcept {
        using unsigned_joint = std::make_unsigned_t<joint>;
        if constexpr (k_saturating) {
            if (v > detail::shift_right(std::numeric_limits<joint>::max(), by)) {
                return std::numeric_limits<joint>::max();
            }
            if (v < detail::shift_right(std::numeric_limits<joint>::min(), by)) {
                return std::numeric_limits<joint>::min();
            }
            return detail::shift_left(v, by);
        }
        else {
            return detail::twos_complement<joint>(
                static_cast<unsigned_joint>(static_cast<unsigned_joint>(v) << static_cast<unsigned>(by)));
        }
    }

    design_type m_design;
};


template <typename S, std::size_t Ch, std::size_t Order, biquad_overflow Overflow = biquad_overflow::unchecked>
using ramped_butterworth =
    ramped_biquad<S, Ch, detail::butterworth_sections_of<Order>::k_value, Overflow>; ///< of order N

template <typename S, std::size_t Ch, std::size_t Sections, biquad_overflow Overflow>
struct is_stage<ramped_biquad<S, Ch, Sections, Overflow>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_RAMPED_BIQUAD_H
