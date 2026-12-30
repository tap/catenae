/// @file crossover.h
/// @brief `crossover`: one port split into bands that sum back to it through an all-pass, in a form
/// that steps to a new design and a form that ramps to one.
///
/// Its input's Ch channels leave as Bands bands side by side, band b's channel c the output's channel
/// `b * Ch + c`, the lowest first. Each of its Bands - 1 crossovers is a Linkwitz-Riley pair of
/// `Order`, 6 dB an octave a step (Linkwitz, "Active Crossover Networks for Noncoincident Drivers",
/// J. Audio Eng. Soc. 24(1), 1976; Lipshitz and Vanderkooy, "In-Phase Crossover Network Design",
/// 34(11), 1986). A range of crossovers is split at its middle one and each side is passed through
/// the all-passes of the crossovers the other goes on to split at (D'Appolito, "Active Realization of
/// Multiway All-Pass Crossover Systems", 35(4), 1987), so the bands are in phase at every frequency,
/// their plain sum, `band_sum`, is one all-pass, and with gains on the bands the sum stays within the
/// gains' range. The input beside that sum is not in phase with it: a dry signal is taken inside the
/// bands. Its sections are `svf`'s, which hold a low corner in `float`, and nothing on the audio path
/// calls the maths library.
///
/// `redesign::steps` is the static form. Its design is a `crossover_design`, it rests at zero, a call
/// compares nothing, and a design set between calls runs from the next frame over the memory the old
/// one left, which clicks: and that memory grows with the `g` of the corner that left it, so a step
/// down from near the top is loud. `redesign::ramps`, the default, is the moving form. Its design is
/// a `ramped_crossover_design`, whose length is always written, 0 for a jump. Each crossover's `g`
/// moves linearly from the one the last frame ran to the new design's, computed from the goal and the
/// frames left and never accumulated, and each frame derives its other words from it, two divisions a
/// crossover at order 8 and one at 4. A ramp starts in the first call of a frame or more whose
/// design's `g` are new, so a design set and replaced before a frame ran is never ramped from, but
/// for the one the stage was reset at; one count of frames serves every crossover, so moving one
/// starts the others' ramps again from where they are; a length alone starts nothing; a state whose
/// `g` is not finite jumps; and a ramp's last frame is one at rest. At rest it is the static form bit
/// for bit, with contraction off. A crossover that moves from high up is ramped: with two bands over
/// 64 frames from a corner at or under 0.4535 of the rate, 20 kHz at 44.1 kHz, and 480 from above it;
/// with more, over 480 from any corner above 0.2083, 10 kHz at 48 kHz, and 64 from lower.
///
/// In Q4.27 the tree is the same over `svf`'s fixed kernel: 64-bit states, 24 bits below the
/// sample's last, each node summed exactly and rounded once, each band rounded once at its port,
/// which ends at 16.0. A step from the top to low corners passes the port first, from 2 bands at
/// either order for an input within 1.0: a band is held there with its sign, 1,335 frames in a move
/// played at order 4 and 2,410 at 8. The kernel holds a state at 180 full scales of 16.0 and what a
/// section hands the next at 64, which no design measured passes at rest. A step can, from 12 bands
/// at order 4 and 7 at 8 within 1.0 and from 2 for an input that fills the format, and steps under
/// 128 frames apart add up; what is lost there can leave the bands wrong, not wrapped, until the
/// memory has died away. Over 480 frames of ramp no move measured within 1.0 passes what the kernel
/// holds, nor, with at most 12 bands at order 4 and 6 at 8, the port. At rest order 8's bands can
/// sum past 16.0, from 10 of them within 1.0; for an input that fills the format a band can pass
/// its port, and the sum 16.0, from 2 bands at either order.
///
/// It assumes that `in` and `out` do not overlap, that `set_design()` is called between calls of
/// `run`, and, in `float` and `double`, that the host's flush-to-zero setting is the one the build
/// states, which the audit level checks on each call. A frame inside a ramp is the static form of its
/// words, in floating point with contraction off alone.
///
/// | Contract   |                                                                                                    |
/// |------------|----------------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in, `port<S, Bands * Ch>` out, band b's channel c at `b * Ch + c`; not in place      |
/// | Ratio      | 1:1, input group 1                                                                                 |
/// | Bands      | 2 to 16, in a design of at most 512 bytes: in double at order 8, 13, and 12 if ramping at 64 bits |
/// | Orders     | 4 and 8                                                                                            |
/// | Configured | `steps`: a `crossover_design`; `ramps`: a `ramped_crossover_design`; `set_design()` between calls  |
/// | State      | two values a section a channel; `ramps` adds each crossover's goal, step and, in floating point,   |
/// |            | floor, and a count                                                                                 |
/// | Rest       | `steps`: at zero; `ramps`: at its design with no ramp running, by `reset`                          |
/// | Workspace  | none                                                                                               |
/// | Sum        | the bands added from band 0 up are the input through one all-pass                                  |
/// | Ramp       | linear in `g`, `goal - step x frames left`; its last frame is the design's own                     |
/// | Latency    | not exact: the sum's delay at DC, and its largest departure, the design's                          |
/// | Tail       | the design's, in either form; a running ramp is in neither                                         |
/// | Cost       | a call of 64 frames, all but its last ramping, is at most 2.44 times one at rest in stereo and     |
/// |            | 2.25 in mono, in a chain with the harness counted; the vectoriser's; float's                       |
/// | Formats    | float, double and q4_27; a q15 or q31 chain converts to q4_27 and back                             |
/// | Limits     | steps, in Q4.27 past the port and the kernel, a ramp's tail and level, low corners, quiet tones on |
/// |            | a constant, peaks, not finite, dry path                                                            |
///
/// Its requirements, @reqref{CAT-CROSSOVER-001} to @reqref{CAT-CROSSOVER-056}, are in
/// `requirements/crossover.sdoc`, its limits @reqref{CAT-CROSSOVER-033} to
/// @reqref{CAT-CROSSOVER-047} and from @reqref{CAT-CROSSOVER-051}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_CROSSOVER_H
#define CATENAE_CROSSOVER_H

#include <utility>

#include "catenae/crossover_design.h"
#include "catenae/detail/crossover_kernel.h"
#include "catenae/one_to_one.h"
#include "catenae/redesign.h"
#include "catenae/splits_into_bands.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// What both forms declare.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order>
    struct crossover_base : one_to_one {
        static_assert(crossover_checks<S, Bands, Order>::k_made, "catenae: a crossover");
        static_assert(Ch >= 1, "catenae: a crossover has a channel or more");

        using input_port  = port<S, Ch>;         ///< what it reads
        using output_port = port<S, Bands * Ch>; ///< what it writes: band b's channel c at `b * Ch + c`
        using workspace   = no_workspace;        ///< nothing

        static constexpr bool is_in_place       = false; ///< a frame out is Bands times as wide as a frame in
        static constexpr bool has_exact_latency = false; ///< a recursion delays each frequency its own way
    };

    /// The audit level's checks of a call.
    template <typename S, std::size_t Ch, std::size_t Bands>
    inline void crossover_call(span<const storage_t<S>> in, span<storage_t<S>> out) noexcept {
        if constexpr (k_audit_level) {
            check_audit(out.size() >= in.size() * Bands, check::index_out_of_range);
            if constexpr (!format_traits<S>::is_fixed_point) {
                check_audit(flush_to_zero_as_stated<S>(), check::flush_to_zero);
            }
        }
        else {
            static_cast<void>(in);
            static_cast<void>(out);
        }
    }

    /// The moving form's state: where each `g` is going, how far it has to go, and each channel's
    /// memory.
    template <typename Kernel, std::size_t Ch, bool Fixed = Kernel::k_fixed>
    struct crossover_ramp_state {
        typename Kernel::gs_type                     goal;      ///< each crossover's `g`, at or going to
        typename Kernel::gs_type                     step;      ///< a frame's change of it
        typename Kernel::gs_type                     floor;     ///< the lower of the ramp's two ends
        std::uint32_t                                remaining; ///< frames of ramp left
        std::array<typename Kernel::memory_type, Ch> ic;        ///< two values a section, in the tree's order
    };

    /// In fixed point a word of the ramp never leaves its two ends, so no lower one is held.
    template <typename Kernel, std::size_t Ch>
    struct crossover_ramp_state<Kernel, Ch, true> {
        typename Kernel::gs_type                     goal;      ///< each crossover's `g`, at or going to
        std::array<std::int64_t, Kernel::k_splits>   step;      ///< a frame's change, 30 fraction bits
        std::uint32_t                                remaining; ///< frames of ramp left
        std::array<typename Kernel::memory_type, Ch> ic;        ///< two values a section, in the tree's order
    };

} // namespace detail


/// `Bands` bands of a `port<S, Ch>`, split at crossovers of `Order`; `Redesign` is how it takes a new
/// design, and its two values are two forms.
template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order = 4, redesign Redesign = redesign::ramps>
class crossover;


/// The static form: a design set between calls runs from the next frame, over the memory left.
template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order>
class crossover<S, Ch, Bands, Order, redesign::steps> : public detail::crossover_base<S, Ch, Bands, Order> {
    using kernel_type = detail::crossover_kernel_for<S, Bands, Order>;
    using value_type  = typename kernel_type::sample_type;

  public:
    using design_type = crossover_design<S, Bands, Order>; ///< what it runs
    using spec_type   = crossover_spec<S, Bands>;          ///< what its designer is asked for
    using workspace   = no_workspace;                      ///< nothing

    static constexpr std::size_t bands = Bands; ///< how many
    static constexpr std::size_t order = Order; ///< each crossover's

    static constexpr bool rests_at_zero = true;

    /// Each channel's memory.
    struct state {
        std::array<typename kernel_type::memory_type, Ch> ic; ///< two values a section, in the tree's order
    };

    static_assert(sizeof(design_type) <= max_configuration_bytes,
                  "catenae: a crossover's design is at most 512 bytes: fewer bands, a lower order, or float");

    /// A crossover of `design`.
    explicit constexpr crossover(const design_type& design) noexcept
    : m_design(design) {}

    /// The static form takes no ramp: this constructor is here to say so.
    template <typename Other, typename = decltype(std::declval<const Other&>().ramp_frames)>
    explicit constexpr crossover(const Other& other) noexcept
    : m_design(other.filter) {
        static_assert(sizeof(Other) == 0,
                      "catenae: redesign::steps takes no ramp: a crossover that ramps is redesign::ramps");
    }

    /// The stage of the design `design_type::from_spec(spec)` makes, or the designer's status.
    /// Outside the audio path.
    static expected<crossover, status> from_spec(const spec_type& spec) noexcept {
        return made<crossover>(design_type::from_spec(spec));
    }

    /// The static form takes no ramp: this overload is here to say so.
    template <typename Frames>
    static expected<crossover, status> from_spec(const spec_type& spec, Frames) noexcept {
        static_assert(sizeof(Frames) == 0,
                      "catenae: redesign::steps takes no ramp: a crossover that ramps is redesign::ramps");
        return from_spec(spec);
    }

    /// The design it runs.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, run from the next frame. Between calls only; it cannot fail.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// The static form takes no ramp: this overload is here to say so.
    template <typename Other, typename = decltype(std::declval<const Other&>().ramp_frames)>
    constexpr void set_design(const Other& other) noexcept {
        static_assert(sizeof(Other) == 0,
                      "catenae: redesign::steps takes no ramp: a crossover that ramps is redesign::ramps");
        m_design = other.filter;
    }

    /// Every frame's bands.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        detail::crossover_call<S, Ch, Bands>(in, out);
        const std::size_t frames = in.size() / Ch;
        if (frames == 0) {
            return 0; // nothing to filter, and an empty buffer's pointer may be null
        }
        kernel_type::template rest<Ch, redesign::steps>(m_design.words(), st.ic, in.data(), out.data(), frames);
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
    design_type m_design;
};


/// The moving form: at rest the static form, and a design whose `g` are new is ramped to.
template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order>
class crossover<S, Ch, Bands, Order, redesign::ramps> : public detail::crossover_base<S, Ch, Bands, Order> {
    using kernel_type = detail::crossover_kernel_for<S, Bands, Order>;
    using value_type  = typename kernel_type::sample_type;
    using gs_type     = typename kernel_type::gs_type;
    using word_type   = typename kernel_type::word_type;

  public:
    using design_type = ramped_crossover_design<S, Bands, Order>; ///< the filter and its ramp's length
    using filter_type = crossover_design<S, Bands, Order>;        ///< the static form's design
    using spec_type   = crossover_spec<S, Bands>;                 ///< what its designer is asked for
    using workspace   = no_workspace;                             ///< nothing

    static constexpr std::size_t bands = Bands; ///< how many
    static constexpr std::size_t order = Order; ///< each crossover's

    /// Where each `g` is going, how far it has to go, and each channel's memory.
    using state = detail::crossover_ramp_state<kernel_type, Ch>;

    static_assert(sizeof(design_type) <= max_configuration_bytes,
                  "catenae: a crossover's design is at most 512 bytes: fewer bands, a lower order, or float");

    /// A crossover of `design`.
    explicit constexpr crossover(const design_type& design) noexcept
    : m_design(design) {}

    /// A crossover of `filter` that ramps over `ramp_frames` when it is changed.
    constexpr crossover(const filter_type& filter, std::uint32_t ramp_frames) noexcept
    : m_design(filter, ramp_frames) {}

    /// The stage of the design `design_type::from_spec(spec, ramp_frames)` makes, or the designer's
    /// status. Outside the audio path.
    static expected<crossover, status> from_spec(const spec_type& spec, std::uint32_t ramp_frames) noexcept {
        return made<crossover>(design_type::from_spec(spec, ramp_frames));
    }

    /// The length is written: this overload is here to say so.
    template <typename Never = void>
    static expected<crossover, status> from_spec(const spec_type& spec) noexcept {
        static_assert(
            sizeof(Never*) == 0,
            "catenae: a crossover that ramps takes its ramp's length: write from_spec(spec, ramp_frames); 0 jumps");
        return from_spec(spec, 0);
    }

    /// The design it runs, or is going to.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, ramped to from the next call of at least one frame, over its own `ramp_frames`.
    /// Between calls only; it cannot fail.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// At the design, with no ramp running and nothing in the filters.
    void reset(state& st) const noexcept {
        st.goal = m_design.filter.g();
        st.step = {};
        if constexpr (!kernel_type::k_fixed) {
            st.floor = st.goal;
        }
        st.remaining = 0;
        st.ic        = {};
    }

    /// Every frame's bands, ramping when the design's `g` have changed.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        detail::crossover_call<S, Ch, Bands>(in, out);
        const std::size_t frames = in.size() / Ch;
        if (frames == 0) {
            return 0;
        }
        // A ramp starts here and nowhere else, so the `g` it starts from are ones a frame ran, or
        // the reset's.
        if (!detail::same_words(st.goal, m_design.filter.g())) {
            start(st);
        }
        const value_type* const from  = in.data();
        value_type* const       to    = out.data();
        std::size_t             frame = 0;
        for (; frame < frames && st.remaining > 1; ++frame) {
            --st.remaining;
            typename kernel_type::words_type words{};
            for (std::size_t s = 0; s < Bands - 1; ++s) {
                words[s] = kernel_type::derive(g_at(st, s));
            }
            for (std::size_t c = 0; c < Ch; ++c) {
                kernel_type::frame(words, st.ic[c], from[frame * Ch + c], to + frame * Bands * Ch + c, Ch);
            }
        }
        if (frame < frames) {
            // The ramp's last frame runs the design's own words, so it is a frame at rest.
            st.remaining = 0;
            kernel_type::template rest<Ch, redesign::ramps>(m_design.filter.words(), st.ic, from + frame * Ch,
                                                            to + frame * Bands * Ch, frames - frame);
        }
        return frames;
    }

    /// The design's `{nominal, deviation}`.
    stage_latency latency() const noexcept {
        return m_design.filter.latency();
    }

    /// The design's exact tail; a running ramp is not in it.
    std::size_t tail_frames() const noexcept {
        return m_design.filter.tail_frames();
    }

    /// The design's practical tail; a running ramp is not in it.
    std::size_t practical_tail_frames() const noexcept {
        return m_design.filter.practical_tail_frames();
    }

    /// The design's residue bound.
    float flush_residue() const noexcept {
        return m_design.filter.flush_residue();
    }

  private:
    /// Crossover `s`'s `g` with the state's frames of ramp left, not below the lower of its ends: in
    /// fixed point the change left floored, which leaves neither end, and the goal where none is left.
    static word_type g_at(const state& st, std::size_t s) noexcept {
        if constexpr (kernel_type::k_fixed) {
            return static_cast<word_type>(st.goal[s]
                                          - shift_right(st.step[s] * static_cast<std::int64_t>(st.remaining), 30));
        }
        else {
            if (st.remaining == 0) {
                return st.goal[s];
            }
            // The comparison is false of a NaN, which the floor holds then as it does a word below it.
            const S g = st.goal[s] - st.step[s] * static_cast<S>(st.remaining);
            return g >= st.floor[s] ? g : st.floor[s];
        }
    }

    /// A ramp to the design from the `g` the last frame ran, or a jump: where the design's ramp is 0
    /// frames, and where a `g` of the state is not finite, from which a ramp would not be either.
    void start(state& st) const noexcept {
        const std::uint32_t most = detail::k_svf_max_ramp_frames;
        std::uint32_t       ramp = m_design.ramp_frames < most ? m_design.ramp_frames : most;
        gs_type             now{};
        for (std::size_t s = 0; s < Bands - 1; ++s) {
            now[s] = g_at(st, s);
            ramp   = detail::svf_finite(now[s]) ? ramp : 0;
        }
        const gs_type goal = m_design.filter.g();
        for (std::size_t s = 0; s < Bands - 1; ++s) {
            if constexpr (kernel_type::k_fixed) {
                st.step[s] = ramp == 0 ? 0 : detail::svf_ramp_step(now[s], goal[s], ramp);
            }
            else {
                st.step[s]  = ramp == 0 ? S{0} : (goal[s] - now[s]) / static_cast<S>(ramp);
                st.floor[s] = ramp != 0 && now[s] < goal[s] ? now[s] : goal[s];
            }
        }
        st.goal      = goal;
        st.remaining = ramp;
    }

    design_type m_design;
};


template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order, redesign Redesign>
struct is_stage<crossover<S, Ch, Bands, Order, Redesign>> : std::true_type {};

template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order, redesign Redesign>
struct splits_into_bands<crossover<S, Ch, Bands, Order, Redesign>> : std::integral_constant<std::size_t, Bands> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_CROSSOVER_H
