/// @file ramped_biquad.h
/// @brief `ramped_biquad`: a cascade of biquad sections whose coefficients ramp when its filter
/// changes, so a redesign does not click; `ramped_butterworth` is a Butterworth's, of order 1 to 16.
///
/// A `ramped_biquad_design<S, Sections>` holds a filter, a `biquad_design`, and a ramp of R frames.
/// At rest the stage is `biquad` of that filter, bit for bit. A design with another filter, set
/// between calls, starts a linear ramp of every coefficient of every section from the rows reached
/// to the new filter's: each frame's rows are computed from the goal, not accumulated, so the R-th
/// frame runs the new filter's rows exactly and the stage is `biquad` of it from there on. In float
/// and double a section's two histories hold products made for the next two frames, so each
/// coefficient is read ahead, in the frame its product is used: b0 in its own, b1 and a1 a frame
/// before, b2 and a2 two. A frame's output is then direct form I's by that frame's rows, but for
/// rounding, and a constant through filters of unity gain at DC is left by the rounding of the rows
/// alone: in float by under 3.5e-5 between 0.01 and 0.1 of the rate, by 1 % between 20 and 40 Hz at
/// 48 kHz over a second. The two frames whose products are made keep the rows they were to have, the
/// line takes the other R - 2, and a length below 3 is 3. In fixed point, direct form I itself, R = 0
/// jumps. A filter set while a ramp runs starts another from where the rows are; a length set shorter
/// than what a running ramp has left gives its rest the new length, so no ramp outlasts the tail's.
/// Every frame's rows lie on the straight line between two stable filters' and so, in exact
/// arithmetic, are a stable filter's themselves; each is rounded, and between the battery's designs
/// it stays one. They are not a design's: halfway between two low-passes is no low-pass, and its
/// resonance can stand above either's. The ramp makes a redesign quiet, not a filter that sweeps.
///
/// A short ramp to a low corner is loud under a tone above it: the new filter takes up the old one's
/// last outputs as its own past and carries on the slope between them. A full-scale tone of 1 to 10 kHz
/// through a fourth-order high-pass moved from 200 to 20 Hz at 48 kHz reaches 8.3 full scales at a
/// length of 0 and 2 over 64 frames, and passes its level by 0.12 over 480; `biquad`, stepped, reaches
/// 2.4. A low-pass at 100 Hz that replaces a filter that passes the tone is loud at every length to
/// 4,800. A tone in or near the transition of both filters is heard too: 50 Hz at half scale, through
/// cuts at 20 Hz to 1 kHz whose order moves between odd and even, passes its level by up to 0.3. Two
/// `biquad`s and a host's linear fade between their outputs, the new one run on the input for 4,800
/// frames first, pass it by about 0.01 there, at more than twice `biquad`'s cost.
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
/// | State       | the rows ramped to and their steps; the frames left; each channel's histories; floating, the     |
/// |             | next frame's b0s; fixed, the rows applied now, their gain shift and the goal's                   |
/// | Rest        | at its filter with no ramp running and the histories empty, by `reset`, not zero                 |
/// | Workspace   | none                                                                                             |
/// | Arithmetic  | `biquad`'s in S: a ramp's frames one at a time, the rest in one run                              |
/// | Ramp        | linear, each frame's row `goal - step x frames left`; floating, over R - 2 frames after two, R   |
/// |             | at least 3; fixed, in integers at the larger gain shift, the last joint's history taken there    |
/// | Overflow    | fixed: `biquad`'s, `unchecked` or `saturates`, at the joints and where a history is taken up     |
/// | Latency     | not exact: the filter's `{nominal, deviation}`, the new filter's from the moment it is set       |
/// | Tail        | the filter's exact and practical tails, each plus the ramp's frames; the filter's residue bound  |
/// | Subnormals  | `biquad`'s: the host's flush-to-zero setting as the build states it, checked at audit            |
/// | Formats     | float, double, q15, q31 and Q4.27                                                                |
/// | Contraction | floating, pinned with it off; under a caller's flags a fused multiply-add can move a ramp's rows |
/// |             | by an ULP                                                                                        |
/// | Cost        | at rest `biquad`'s and a look at the rows and the count a call; a ramp's frame, and a call in    |
/// |             | one, adds a multiply and a subtraction a coefficient for all channels, in fixed point a shift    |
/// | Limits      | a tone heard through a ramp, and loud through a short one to a low corner; rows between two      |
/// |             | filters that are no design, louder than either, as a jump can be; stability while they move, not |
/// |             | proven; a constant left by the rows' rounding; a non-finite input, as `biquad`; filters whose    |
/// |             | coefficients are further apart than S's largest value, whose ramp is not finite; fixed,          |
/// |             | a constant left by a few LSB of q31; adjustments inside the word as measured, and between unlike |
/// |             | filters a joint past it, which can leave the output wrong until a reset                          |
///
/// Its requirements, @reqref{CAT-RAMPED-BIQUAD-001} to @reqref{CAT-RAMPED-BIQUAD-013} and
/// @reqref{CAT-RAMPED-BIQUAD-015} to @reqref{CAT-RAMPED-BIQUAD-025}, are in
/// `requirements/ramped_biquad.sdoc`, its limits @reqref{CAT-RAMPED-BIQUAD-011} to
/// @reqref{CAT-RAMPED-BIQUAD-013}, @reqref{CAT-RAMPED-BIQUAD-015} and @reqref{CAT-RAMPED-BIQUAD-018}
/// to @reqref{CAT-RAMPED-BIQUAD-023}, and @reqref{CAT-RAMPED-BIQUAD-025}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_RAMPED_BIQUAD_H
#define CATENAE_RAMPED_BIQUAD_H

#include "catenae/biquad.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// Whether a caller's filter may ramp over `frames`: its tails with the ramp's frames, 3 at least,
    /// are under the limit a caller's own design holds, so a chain asked for the sum does not stop.
    template <typename Filter>
    constexpr bool rows_ramp_ok(const Filter& filter, std::uint32_t frames) noexcept {
        const std::size_t ramp = frames > 3 ? frames : 3;
        return ramp < k_rows_tail_limit && filter.tail_frames() < k_rows_tail_limit - ramp
               && filter.practical_tail_frames() < k_rows_tail_limit - ramp;
    }

} // namespace detail


/// What a ramped biquad is configured with: the filter it runs and how long a change of filter
/// takes. An aggregate, `{filter, ramp_frames}`, and what `ramped_biquad<S, Ch, Sections>::design()`
/// returns and `set_design()` takes, whatever the channel count: an equaliser's band in a `mailbox`.
template <typename S, std::size_t Sections = 1>
struct ramped_biquad_design {
    using filter_type = biquad_design<S, Sections>; ///< the sections and the numbers they report

    filter_type   filter;      ///< the filter it runs, or is ramping to
    std::uint32_t ramp_frames; ///< the frames a change of filter is spread over; in float and double at least 3

    /// One section from the cookbook with a ramp of `frames`, or the designer's status. Outside
    /// the audio path.
    static expected<ramped_biquad_design, status> from_spec(const biquad_spec& spec, std::uint32_t frames) noexcept {
        const expected<filter_type, status> designed = filter_type::from_spec(spec);
        if (!designed) {
            return unexpected(designed.error());
        }
        return ramped_biquad_design{*designed, frames};
    }

    /// A caller's own sections (`biquad_rows.h`) with a ramp of `frames`, or the status:
    /// `out_of_range` too where a tail and the ramp are 2^31 frames or more together. Outside the
    /// audio path.
    static expected<ramped_biquad_design, status> from_rows(const biquad_rows<Sections>& rows,
                                                            std::uint32_t                frames) noexcept {
        const expected<filter_type, status> designed = filter_type::from_rows(rows);
        if (!designed) {
            return unexpected(designed.error());
        }
        if (!detail::rows_ramp_ok(*designed, frames)) {
            return unexpected(status::out_of_range);
        }
        return ramped_biquad_design{*designed, frames};
    }

    /// The same with the latency stated by the caller.
    static expected<ramped_biquad_design, status> from_rows(const biquad_rows<Sections>& rows, stage_latency latency,
                                                            std::uint32_t frames) noexcept {
        const expected<filter_type, status> designed = filter_type::from_rows(rows, latency);
        if (!designed) {
            return unexpected(designed.error());
        }
        if (!detail::rows_ramp_ok(*designed, frames)) {
            return unexpected(status::out_of_range);
        }
        return ramped_biquad_design{*designed, frames};
    }

    /// A copy with this `filter`.
    constexpr ramped_biquad_design with_filter(const filter_type& value) const noexcept {
        return with(*this, &ramped_biquad_design::filter, value);
    }

    /// A copy with this `ramp_frames`.
    constexpr ramped_biquad_design with_ramp_frames(std::uint32_t value) const noexcept {
        return with(*this, &ramped_biquad_design::ramp_frames, value);
    }
};


namespace detail {

    /// What a floating ramped cascade keeps: the rows ramped to and their steps, the next frame's b0
    /// of each section, the frames of ramp left, and each channel's histories, which hold the other
    /// four coefficients of the next frame and b2 and a2 of the one after.
    template <typename S, std::size_t Ch, std::size_t Sections, bool Fixed = format_traits<S>::is_fixed_point>
    struct ramped_biquad_state {
        using table_type = typename biquad_design<S, Sections>::table_type; ///< every section's row

        table_type                                  goal;      ///< the rows being ramped to, or run at rest
        table_type                                  step;      ///< per frame, while a ramp runs
        std::array<storage_t<S>, Sections>          next_b0;   ///< each section's b0 in the next frame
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

    /// The stage of the design `design_type::from_spec(spec, ramp_frames)` makes, one section from the
    /// cookbook, or the designer's status. Outside the audio path.
    static expected<ramped_biquad, status> from_spec(const biquad_spec& spec, std::uint32_t ramp_frames) noexcept {
        return made<ramped_biquad>(design_type::from_spec(spec, ramp_frames));
    }

    /// The stage of a caller's own sections (`biquad_rows.h`) with a ramp of `ramp_frames`, or the
    /// status. Outside the audio path.
    static expected<ramped_biquad, status> from_rows(const biquad_rows<Sections>& rows,
                                                     std::uint32_t                ramp_frames) noexcept {
        return made<ramped_biquad>(design_type::from_rows(rows, ramp_frames));
    }

    /// The same with the latency stated by the caller.
    static expected<ramped_biquad, status> from_rows(const biquad_rows<Sections>& rows, stage_latency latency,
                                                     std::uint32_t ramp_frames) noexcept {
        return made<ramped_biquad>(design_type::from_rows(rows, latency, ramp_frames));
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
        st.goal      = m_design.filter.table();
        st.step      = {};
        st.remaining = 0;
        if constexpr (k_fixed) {
            st.current    = m_design.filter.table();
            st.shift      = m_design.filter.gain_shift();
            st.goal_shift = m_design.filter.gain_shift();
        }
        else {
            for (std::size_t s = 0; s < Sections; ++s) {
                st.next_b0[s] = st.goal[s][0];
            }
        }
        st.z = {};
    }

    /// Every frame through the sections, their rows ramping when the filter has changed.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        if constexpr (detail::k_audit_level) {
            check_audit(out.size() >= in.size(), check::index_out_of_range);
            if constexpr (!k_fixed) {
                check_audit(flush_to_zero_as_stated<value_type>(), check::flush_to_zero);
            }
        }
        const table_type& rows = m_design.filter.table();
        const int         k    = m_design.filter.gain_shift();
        // A new filter starts a ramp from where the rows are. So does a length shorter than what
        // a running ramp has left: its rest takes the new length, and no ramp is left more frames
        // than the length the tail is reported from. In float and double a call of no frames starts
        // none: the rows a ramp starts from are worked out from the last one's goal and steps, so a
        // filter set and replaced before any frame ran would leave them rounded.
        const std::size_t frames  = in.size() / Ch;
        const bool        changed = !same_rows(st.goal, rows) || !same_shift(st, k) || st.remaining > whole_ramp();
        std::size_t       ramping = 0;
        if constexpr (k_fixed) {
            if (changed) {
                start_fixed(st, rows, k);
            }
            ramping = frames < st.remaining ? frames : st.remaining;
            if (ramping > 0) {
                ramp_fixed(st, in.data(), ramping, out.data());
            }
        }
        else if (frames > 0 && (changed || st.remaining > 0)) {
            // The second frame's rows are worked out while the state still holds the goal and the
            // steps that settled them: back from a new goal, they would be rounded by its size.
            const table_type second = second_rows(st);
            if (changed) {
                start(st, rows, second);
            }
            ramping = frames < st.remaining ? frames : st.remaining;
            ramp(st, second, in.data(), ramping, out.data());
        }
        // The rest is at the filter: `biquad`'s kernel over a run, on the histories the ramp left.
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

    /// The filter's exact tail and the ramp's length, at least 3 in float and double: a ramp that
    /// is running ends within it, run() shortening one that has more left, and the filter's tail
    /// holds from any history.
    std::size_t tail_frames() const noexcept {
        return m_design.filter.tail_frames() + whole_ramp();
    }

    /// The filter's practical tail and the ramp's length.
    std::size_t practical_tail_frames() const noexcept {
        return m_design.filter.practical_tail_frames() + whole_ramp();
    }

    /// The filter's residue bound.
    float flush_residue() const noexcept {
        return m_design.filter.flush_residue();
    }

  private:
    using joint = typename detail::biquad_history<S>::type;

    /// The frames a change of filter takes: the length configured, and in float and double at least
    /// 3, since the next two frames' rows are already in the histories.
    constexpr std::uint32_t whole_ramp() const noexcept {
        return (k_fixed || m_design.ramp_frames > 3) ? m_design.ramp_frames : 3;
    }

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

    /// The steps to go in the second of a ramp's frames with `left` left: none once the ramp is there.
    static constexpr value_type steps_after(std::uint32_t left) noexcept {
        return static_cast<value_type>(left > 2 ? left - 2 : 0);
    }

    /// The rows `steps` steps before the goal. In float and double.
    static table_type rows_before(const state& st, value_type steps) noexcept {
        table_type rows{};
        for (std::size_t s = 0; s < Sections; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                rows[s][j] = st.goal[s][j] - st.step[s][j] * steps;
            }
        }
        return rows;
    }

    /// The rows of the second frame from here as the state has them: the goal's at rest. The first
    /// history holds a product made with that frame's b1 and a1 in the frame before it. In float
    /// and double.
    static table_type second_rows(const state& st) noexcept {
        return st.remaining > 0 ? rows_before(st, steps_after(st.remaining)) : st.goal;
    }

    /// A ramp to `rows` over the design's length, in float and double. The histories hold products
    /// made for the next two frames, so those keep their rows, and the line to the new ones starts
    /// from the second's, `second`, over the length less 2.
    void start(state& st, const table_type& rows, const table_type& second) const noexcept {
        const std::uint32_t length = whole_ramp();
        const value_type    frames = static_cast<value_type>(length - 2);
        for (std::size_t s = 0; s < Sections; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                st.step[s][j] = (rows[s][j] - second[s][j]) / frames;
            }
        }
        st.goal      = rows;
        st.remaining = length;
    }

    /// The same in fixed point, from the rows applied now to `rows` at gain shift `k`; a length of
    /// 0 is the jump to them.
    void start_fixed(state& st, const table_type& rows, int k) const noexcept {
        const std::uint32_t length = whole_ramp();
        st.goal                    = rows;
        st.goal_shift              = k;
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
                st.step[s][j]                 = shift_left(difference, 30) / static_cast<std::int64_t>(length);
            }
        }
        st.remaining = length;
    }

    /// `n` frames of a ramp that has at least `n` left, the second's rows `second`, in float and
    /// double. A frame's rows are the goal less as many steps as there are frames left after it, but
    /// the first two's are settled before the ramp, and every coefficient is read where its product is
    /// used: a frame runs its own b0, b1 and a1 of the next frame and b2 and a2 of the one after
    /// that, since what the kernel writes into z1 is added to the next frame's output and what it
    /// writes into z2 to the one after's. Its output is then direct form I's by its own rows,
    /// exactly but for rounding, with no product in it made by another frame's.
    static void ramp(state& st, const table_type& second, const value_type* in, std::size_t n,
                     value_type* out) noexcept {
        std::uint32_t left = st.remaining;
        auto          b0   = st.next_b0;
        table_type    next = second;
        table_type    rows{};
        for (std::size_t f = 0; f < n; ++f) {
            --left;
            const table_type after = rows_before(st, steps_after(left));
            for (std::size_t s = 0; s < Sections; ++s) {
                rows[s] = {b0[s], next[s][1], after[s][2], next[s][3], after[s][4]};
                b0[s]   = next[s][0];
            }
            next = after;
            for (std::size_t c = 0; c < Ch; ++c) {
                out[f * Ch + c] = detail::biquad_cascade_frame<value_type, Sections>(
                    rows, st.z.data() + c * 2 * Sections, in[f * Ch + c]);
            }
        }
        st.remaining = left;
        st.next_b0   = b0;
    }

    /// `n` frames of a ramp that has at least `n` left, in fixed point: the goal is taken to the
    /// ramp's shift for the ramp, and the ramp's last frame runs the goal's own rows at its own
    /// shift, the last joint's history taken there first.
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
                const std::int64_t back = shift_right(step[s][j] * to_go, 30);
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
            const std::int64_t c  = rows[Sections - 1][j];
            rows[Sections - 1][j] = narrow<std::int32_t>(shift_right(c + shift_left(std::int64_t{1}, by - 1), by));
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
            if (v > shift_right(std::numeric_limits<joint>::max(), by)) {
                return std::numeric_limits<joint>::max();
            }
            if (v < shift_right(std::numeric_limits<joint>::min(), by)) {
                return std::numeric_limits<joint>::min();
            }
            return shift_left(v, by);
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
    ramped_biquad<S, Ch, detail::butterworth_sections_of<Order>::k_value, Overflow>; ///< of order `Order`, 1 to 16

template <typename S, std::size_t Ch, std::size_t Sections, biquad_overflow Overflow>
struct is_stage<ramped_biquad<S, Ch, Sections, Overflow>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_RAMPED_BIQUAD_H
