/// @file ramped_biquad.h
/// @brief `ramped_biquad`: a cascade of biquad sections whose coefficients ramp when its filter
/// changes, so a redesign does not click; `ramped_butterworth` is the cascade of an even order.
///
/// A `ramped_biquad_design<S, Sections>` holds a filter, a `biquad_design`, and a ramp of R frames.
/// At rest the stage is `biquad` of that filter, bit for bit. A design with another filter, set
/// between calls, starts a linear ramp of every coefficient of every section from the rows applied
/// now to the new filter's: each frame's rows are computed from the goal, not accumulated, so the
/// R-th frame runs the new filter's rows exactly and the stage is `biquad` of it from there on;
/// R = 0 jumps, as `biquad` does. A filter set while a ramp runs starts another from where the rows
/// are, so a new filter each call moves the rows a fraction of the way each time; a length set
/// shorter than what a running ramp has left gives its rest the new length, so no ramp outlasts the
/// length the design holds. Every frame's rows lie on the straight line between two stable filters'
/// and so, in exact arithmetic, are a stable filter's themselves; each is rounded, and between the
/// battery's designs it stays one. They are not a design's: halfway between two low-passes is no
/// low-pass, and its resonance can stand above either's. The ramp makes a redesign quiet; it does
/// not make a filter that sweeps. It is in float and double: the fixed formats' designs are scaled
/// each for itself, which a ramp between two of them does not yet answer.
///
/// | Contract    |                                                                                                  |
/// |-------------|--------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out                                                                         |
/// | Ratio       | 1:1, in place, input group 1                                                                     |
/// | Configured  | a `ramped_biquad_design<S, Sections>`: a filter and a ramp length; `set_design()` between calls  |
/// | State       | the rows applied now, their goal and their steps; the frames left; each channel's histories      |
/// | Rest        | at its filter with no ramp running and the histories empty, by `reset`, not zero                 |
/// | Workspace   | none                                                                                             |
/// | Arithmetic  | `biquad`'s, transposed direct form II in S: a ramp's frames one at a time, the rest in blocks    |
/// | Ramp        | linear, each row `goal - step x frames left`, one count for every coefficient                    |
/// | Latency     | not exact: the filter's `{nominal, deviation}`, the new filter's from the moment it is set       |
/// | Tail        | the filter's exact and practical tails, each plus the ramp's length; the filter's residue bound  |
/// | Subnormals  | `biquad`'s: the host's flush-to-zero setting as the build states it, checked at audit            |
/// | Formats     | float and double                                                                                 |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add can move a ramp's rows by an ULP |
/// | Cost        | at rest `biquad`'s and a look at the rows and the count a call; a ramp's frame adds a multiply   |
/// |             | and a subtraction a coefficient, whatever the channel count                                      |
/// | Limits      | a transient that is smaller, not none; rows between two filters that are no design and can be    |
/// |             | louder than either; stability while they move, not proven; a non-finite input, as `biquad`;      |
/// |             | two filters' coefficients further apart than S's largest value, whose ramp is not finite         |
///
/// Its requirements, @reqref{CAT-RAMPED-BIQUAD-001} to @reqref{CAT-RAMPED-BIQUAD-015}, are in
/// `requirements/ramped_biquad.sdoc`, its limits @reqref{CAT-RAMPED-BIQUAD-011} to
/// @reqref{CAT-RAMPED-BIQUAD-015}.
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


/// A cascade of `Sections` biquads over a `port<S, Ch>`, its coefficients ramped when its filter
/// changes.
template <typename S, std::size_t Ch, std::size_t Sections = 1>
class ramped_biquad : public one_to_one {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "catenae: ramped_biquad is float or double; a fixed-point redesign is not ramped yet");
    static_assert(Ch >= 1, "catenae: a biquad has at least one channel");

  public:
    using input_port  = port<S, Ch>;                       ///< what it reads
    using output_port = port<S, Ch>;                       ///< what it writes
    using design_type = ramped_biquad_design<S, Sections>; ///< what it is configured with
    using filter_type = typename design_type::filter_type; ///< the filter a design holds
    using table_type  = typename filter_type::table_type;  ///< every section's row, in order

  private:
    using value_type = storage_t<S>;

  public:
    static constexpr bool is_in_place       = true;
    static constexpr bool has_exact_latency = false; ///< a recursion delays each frequency its own way

    /// Where the ramp has got to, and every channel's history.
    struct state {
        table_type                                current;   ///< the rows applied to the last frame
        table_type                                goal;      ///< the rows being ramped to
        table_type                                step;      ///< per frame, while a ramp runs
        std::uint32_t                             remaining; ///< frames of ramp left
        std::array<value_type, Ch * 2 * Sections> z;         ///< per channel z1 then z2 of each section
    };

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
        st.step      = table_type{};
        st.remaining = 0;
        st.z         = {};
    }

    /// Every frame through the sections, their rows ramping when the filter has changed.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        if constexpr (detail::k_audit_level) {
            detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
            detail::check_audit(detail::flush_to_zero_as_stated<value_type>(), check::flush_to_zero);
        }
        const table_type& rows = m_design.filter.table();
        // A new filter starts a ramp from where the rows are. So does a length shorter than what
        // a running ramp has left: its rest takes the new length, or jumps at 0, and no ramp is
        // left more frames than the length the tail is reported from.
        if (!same_rows(st.goal, rows) || st.remaining > m_design.ramp_frames) {
            st.goal = rows;
            if (m_design.ramp_frames == 0) {
                st.current   = rows;
                st.remaining = 0;
            }
            else {
                const value_type length = static_cast<value_type>(m_design.ramp_frames);
                for (std::size_t s = 0; s < Sections; ++s) {
                    for (std::size_t j = 0; j < 5; ++j) {
                        st.step[s][j] = (rows[s][j] - st.current[s][j]) / length;
                    }
                }
                st.remaining = m_design.ramp_frames;
            }
        }
        const std::size_t frames  = in.size() / Ch;
        const std::size_t ramping = frames < st.remaining ? frames : st.remaining;
        if (ramping > 0) {
            ramp(st, in.data(), ramping, out.data());
        }
        // The rest is at the filter: `biquad`'s block kernel, on the histories the ramp left.
        detail::biquad_cascade_block<value_type, Sections, Ch>(rows, st.z.data(), in.data() + ramping * Ch,
                                                               frames - ramping, out.data() + ramping * Ch);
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
    /// Whether two tables hold the same rows, bit for bit: every coefficient read into an integer
    /// (DEV-006) and the differences gathered. Not one comparison of the tables' bytes, which is
    /// a call into the C library, and on a target whose library compares a byte at a time that
    /// call costs as much as the frames of a call at rest.
    static bool same_rows(const table_type& a, const table_type& b) noexcept {
        using bits_type = std::conditional_t<sizeof(value_type) == sizeof(std::uint32_t), std::uint32_t, std::uint64_t>;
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

    /// `n` frames of a ramp that has at least `n` left: each frame's rows from the goal, the
    /// goal less as many steps as there are frames left, then every channel through them by the
    /// per-frame kernel. The rows of the last frame are left in the state, where another ramp
    /// starts from; a ramp that ends here leaves the goal's.
    static void ramp(state& st, const value_type* in, std::size_t n, value_type* out) noexcept {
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

    design_type m_design;
};


template <typename S, std::size_t Ch, std::size_t Order>
using ramped_butterworth = ramped_biquad<S, Ch, detail::butterworth_sections_of<Order>::k_value>; ///< of order N

template <typename S, std::size_t Ch, std::size_t Sections>
struct is_stage<ramped_biquad<S, Ch, Sections>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_RAMPED_BIQUAD_H
