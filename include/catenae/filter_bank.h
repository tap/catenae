/// @file filter_bank.h
/// @brief `filter_bank`: a band-pass at each band of a list, the bands side by side on its output, in
/// a form that steps to a new design and a form that ramps to one.
///
/// Its input's Ch channels leave as Bands bands side by side, band b's channel c the output's channel
/// `b * Ch + c`. A band is a Butterworth band-pass of order `2 * Sections`, that many state-variable
/// sections in cascade read at their band node, each scaled at its output, so the band's peak is 0
/// dB. The bands overlap as Butterworth skirts do and do not sum to the input: this is a bank that
/// analyses, and bands that sum back are a `crossover`'s. Each band's edges are even in ratio about
/// its own centre, so the bands of an uneven list do not meet at the list's edges. Every band runs at
/// the stage's rate, the lowest at the rate the highest one needs.
///
/// `redesign::steps`, the default, is the static form. Its design is a `filter_bank_design`, it rests
/// at zero, a call compares nothing, and a design set between calls runs from the next frame over the
/// memory the old one left, which clicks: a tone at a band's centre starts `20 log10(Q old / Q new)`
/// from its new level, and a move from a centre near the top is louder by far. `redesign::ramps` is
/// the moving form. Its design is a `ramped_filter_bank_design`, whose length is always written, 0
/// for a jump. Every section's `g`, `k` and `m1` move linearly from the ones the last frame ran to
/// the new design's, each frame's computed from the goal and the frames left and never accumulated,
/// `a1` and `a2` derived from them, one division a section. A ramp starts in the first call of a
/// frame or more whose words are not the ones the state is going to, so a design set and replaced
/// before a frame ran is never ramped from, but for the one the stage was reset at; one count of
/// frames serves every band; a length alone starts nothing; a state with a word that is not finite
/// jumps; and a ramp's last frame is one at rest. At rest it is the static form bit for bit, with
/// contraction off.
///
/// A host that moves a bank under a signal uses the moving form, and a far move goes through designs
/// between: even in the logarithms of the centre and of Q, one for each third of an octave of the
/// larger change, each over 480 frames or more, all of them over at least the sharper Q over the lower
/// centre in frames where either falls, and over 4,800 from a centre above 20 kHz at 48 kHz. A Q that
/// falls comes out louder even so, a tone at up to +5.0 dB at one section and +12.6 at four.
///
/// It assumes that `in` and `out` do not overlap, that `set_design()` is called between calls of
/// `run`, that a table it views outlives it and is written only between its calls, `set_design()`
/// with a design of the new words and their numbers following before the next, and that the host's
/// flush-to-zero setting is the one the build states, which the audit level checks on each call.
///
/// | Contract   |                                                                                                    |
/// |------------|----------------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in, `port<S, Bands * Ch>` out, band b's channel c at `b * Ch + c`; not in place      |
/// | Ratio      | 1:1, input group 1                                                                                 |
/// | Configured | `steps`: a `filter_bank_design`; `ramps`: a `ramped_filter_bank_design`; `set_design()` between    |
/// |            | calls; a design past 512 bytes is a view, and so is the bank that holds it                         |
/// | State      | two values a section a channel; `ramps` adds eight words a section and a count                     |
/// | Rest       | `steps`: at zero; `ramps`: at its design with no ramp running, by `reset`                          |
/// | Workspace  | none                                                                                               |
/// | Ramp       | linear in `g`, `k` and `m1`; `ramps` compares three words a section at every call to notice it     |
/// | Latency    | not exact: the middle of the bands' delays and half their spread, the design's                     |
/// | Tail       | the design's, in either form; a running ramp is in neither                                         |
/// | Formats    | float and double                                                                                   |
/// | Limits     | steps, a ramp's level and tail, words between unlike bands, the latency, not finite, contraction   |
///
/// Its requirements, @reqref{CAT-FILTER-BANK-001} to @reqref{CAT-FILTER-BANK-035}, are in
/// `requirements/filter_bank.sdoc`, its limits @reqref{CAT-FILTER-BANK-027} to
/// @reqref{CAT-FILTER-BANK-035}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FILTER_BANK_H
#define CATENAE_FILTER_BANK_H

#include <utility>

#include "catenae/detail/crossover_kernel.h"
#include "catenae/detail/filter_bank_kernel.h"
#include "catenae/filter_bank_design.h"
#include "catenae/one_to_one.h"
#include "catenae/redesign.h"
#include "catenae/splits_into_bands.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// What both forms declare.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections>
    struct filter_bank_base : one_to_one {
        static_assert(filter_bank_checks<S, Bands, Sections>::k_made, "catenae: a filter bank");
        static_assert(Ch >= 1, "catenae: a filter bank has a channel or more");

        using input_port  = port<S, Ch>;         ///< what it reads
        using output_port = port<S, Bands * Ch>; ///< what it writes: band b's channel c at `b * Ch + c`
        using workspace   = no_workspace;        ///< nothing

        static constexpr bool is_in_place       = false; ///< a frame out is Bands times as wide as a frame in
        static constexpr bool has_exact_latency = false; ///< a recursion delays each frequency its own way
    };

    /// The audit level's checks of a call.
    template <typename S, std::size_t Bands>
    inline void filter_bank_call(span<const S> in, span<S> out) noexcept {
        if constexpr (k_audit_level) {
            check_audit(out.size() >= in.size() * Bands, check::index_out_of_range);
            check_audit(flush_to_zero_as_stated<S>(), check::flush_to_zero);
        }
        else {
            static_cast<void>(in);
            static_cast<void>(out);
        }
    }

} // namespace detail


/// A band-pass at each of `Bands` bands of a `port<S, Ch>`, `Sections` sections each; `Redesign` is
/// how it takes a new design, and its two values are two forms.
template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections = 1, redesign Redesign = redesign::steps>
class filter_bank;


/// The static form: a design set between calls runs from the next frame, over the memory left.
template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections>
class filter_bank<S, Ch, Bands, Sections, redesign::steps> : public detail::filter_bank_base<S, Ch, Bands, Sections> {
  public:
    using design_type = filter_bank_design<S, Bands, Sections>; ///< what it runs
    using spec_type   = filter_bank_spec<S, Bands>;             ///< what its designer is asked for
    using workspace   = no_workspace;                           ///< nothing

    static constexpr std::size_t bands    = Bands;    ///< how many
    static constexpr std::size_t sections = Sections; ///< a band's

    static constexpr bool rests_at_zero = true;

    /// Each band's memory.
    struct state {
        detail::filter_bank_memory<S, Ch, Bands, Sections> ic; ///< two values a section, a channel, a band
    };

    /// A bank of `design`.
    explicit constexpr filter_bank(const design_type& design) noexcept
    : m_design(design) {}

    /// The static form takes no ramp: this constructor is here to say so.
    template <typename Other, typename = decltype(std::declval<const Other&>().ramp_frames)>
    explicit constexpr filter_bank(const Other& other) noexcept
    : m_design(other.filter) {
        static_assert(sizeof(Other) == 0,
                      "catenae: redesign::steps takes no ramp: a filter bank that ramps is redesign::ramps");
    }

    /// The stage of the design `design_type::from_spec(spec)` makes, its sections held, or the
    /// designer's status. Outside the audio path.
    static expected<filter_bank, status> from_spec(const spec_type& spec) noexcept {
        return made<filter_bank>(design_type::from_spec(spec));
    }

    /// The stage of a larger design, its sections written into `table`, which the bank views and its
    /// caller keeps, or the designer's status. Outside the audio path.
    static expected<filter_bank, status> from_spec(const spec_type&                        spec,
                                                   span<band_section<S>, Bands * Sections> table) noexcept {
        return made<filter_bank>(design_type::from_spec(spec, table));
    }

    /// The static form takes no ramp: this overload is here to say so.
    template <typename Frames, typename = std::enable_if_t<std::is_arithmetic<Frames>::value>>
    static expected<filter_bank, status> from_spec(const spec_type&, Frames) noexcept {
        static_assert(sizeof(Frames) == 0,
                      "catenae: redesign::steps takes no ramp: a filter bank that ramps is redesign::ramps");
        return unexpected(status::unsupported);
    }

    /// The static form takes no ramp: this overload is here to say so.
    template <typename Frames>
    static expected<filter_bank, status> from_spec(const spec_type&, span<band_section<S>, Bands * Sections>,
                                                   Frames) noexcept {
        static_assert(sizeof(Frames) == 0,
                      "catenae: redesign::steps takes no ramp: a filter bank that ramps is redesign::ramps");
        return unexpected(status::unsupported);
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
                      "catenae: redesign::steps takes no ramp: a filter bank that ramps is redesign::ramps");
        m_design = other.filter;
    }

    /// Every frame's bands.
    std::size_t run(state& st, workspace&, span<const S> in, span<S> out) const noexcept {
        detail::filter_bank_call<S, Bands>(in, out);
        const std::size_t frames = in.size() / Ch;
        if (frames == 0) {
            return 0; // nothing to filter, and an empty buffer's pointer may be null
        }
        detail::filter_bank_rest<redesign::steps, S, Ch, Bands, Sections>(m_design.data(), st.ic, in.data(), out.data(),
                                                                          frames);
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


/// The moving form: at rest the static form, and a design whose `g`, `k` or `m1` are new is ramped to.
template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections>
class filter_bank<S, Ch, Bands, Sections, redesign::ramps> : public detail::filter_bank_base<S, Ch, Bands, Sections> {
    static constexpr std::size_t k_count = Bands * Sections; ///< every section

  public:
    using design_type = ramped_filter_bank_design<S, Bands, Sections>; ///< the filter and its ramp's length
    using filter_type = filter_bank_design<S, Bands, Sections>;        ///< the static form's design
    using spec_type   = filter_bank_spec<S, Bands>;                    ///< what its designer is asked for
    using workspace   = no_workspace;                                  ///< nothing

    static constexpr std::size_t bands    = Bands;    ///< how many
    static constexpr std::size_t sections = Sections; ///< a band's

    /// Where every section's words are going, how far they have to go, and each band's memory. The
    /// words are the state's own copy, since a design may view a table its caller writes again.
    struct state {
        std::array<detail::band_ramp<S>, k_count>          ramp;      ///< each section's words
        std::uint32_t                                      remaining; ///< frames of ramp left
        detail::filter_bank_memory<S, Ch, Bands, Sections> ic;        ///< two values a section, a channel, a band
    };

    /// A bank of `design`.
    explicit constexpr filter_bank(const design_type& design) noexcept
    : m_design(design) {}

    /// A bank of `filter` that ramps over `ramp_frames` when it is changed.
    constexpr filter_bank(const filter_type& filter, std::uint32_t ramp_frames) noexcept
    : m_design(filter, ramp_frames) {}

    /// The stage of the design `design_type::from_spec(spec, ramp_frames)` makes, its sections held,
    /// or the designer's status. Outside the audio path.
    static expected<filter_bank, status> from_spec(const spec_type& spec, std::uint32_t ramp_frames) noexcept {
        return made<filter_bank>(design_type::from_spec(spec, ramp_frames));
    }

    /// The length is written: this overload is here to say so.
    template <typename Never = void>
    static expected<filter_bank, status> from_spec(const spec_type&) noexcept {
        static_assert(sizeof(Never*) == 0,
                      "catenae: a filter bank that ramps takes its ramp's length: write from_spec(spec, ramp_frames), "
                      "or from_spec(spec, table, ramp_frames) where its design views a table; 0 jumps");
        return unexpected(status::unsupported);
    }

    /// The stage of a larger design, its sections written into `table`, which the bank views and its
    /// caller keeps, or the designer's status. Outside the audio path.
    static expected<filter_bank, status> from_spec(const spec_type& spec, span<band_section<S>, k_count> table,
                                                   std::uint32_t ramp_frames) noexcept {
        return made<filter_bank>(design_type::from_spec(spec, table, ramp_frames));
    }

    /// The length is written: this overload is here to say so.
    template <typename Never = void>
    static expected<filter_bank, status> from_spec(const spec_type&, span<band_section<S>, k_count>) noexcept {
        static_assert(sizeof(Never*) == 0, "catenae: a filter bank that ramps takes its ramp's length: write "
                                           "from_spec(spec, table, ramp_frames); 0 jumps");
        return unexpected(status::unsupported);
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
        settle(st);
        st.ic = {};
    }

    /// Every frame's bands, ramping when the design's words have changed.
    std::size_t run(state& st, workspace&, span<const S> in, span<S> out) const noexcept {
        detail::filter_bank_call<S, Bands>(in, out);
        const std::size_t frames = in.size() / Ch;
        if (frames == 0) {
            return 0;
        }
        // A ramp starts here and nowhere else, so the words it starts from are ones a frame ran, or
        // the reset's.
        if (is_new(st)) {
            start(st);
        }
        std::size_t moving = 0;
        if (st.remaining > 1) {
            const std::size_t before_last = st.remaining - 1;
            moving                        = frames < before_last ? frames : before_last;
            ramp(st, in.data(), out.data(), moving);
            st.remaining -= static_cast<std::uint32_t>(moving);
        }
        if (moving < frames) {
            // The ramp's last frame runs the design's own words, so it is a frame at rest.
            st.remaining = 0;
            detail::filter_bank_rest<redesign::ramps, S, Ch, Bands, Sections>(
                m_design.filter.data(), st.ic, in.data() + moving * Ch, out.data() + moving * Bands * Ch,
                frames - moving);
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
    /// Whether the design's words, read through its view where it holds one, are others than the
    /// state's goal. At rest every section is read: what a call costs over the static form's.
    bool is_new(const state& st) const noexcept {
        const band_section<S>* const rows = m_design.filter.data();
        for (std::size_t i = 0; i < k_count; ++i) {
            if (!detail::same_words(st.ramp[i].goal, detail::band_words_of(rows[i]))) {
                return true;
            }
        }
        return false;
    }

    /// The state at the design's words with no ramp running, its memory left alone.
    void settle(state& st) const noexcept {
        const band_section<S>* const rows = m_design.filter.data();
        for (std::size_t i = 0; i < k_count; ++i) {
            const detail::band_words<S> goal = detail::band_words_of(rows[i]);
            st.ramp[i]                       = {goal, {}, {goal[0], goal[1]}};
        }
        st.remaining = 0;
    }

    /// Whether every word the last frame ran is finite; a ramp from one that is not would not be.
    static bool is_finite(const state& st) noexcept {
        for (const detail::band_ramp<S>& r : st.ramp) {
            for (const S word : detail::band_words_at(r, st.remaining)) {
                if (!detail::svf_finite(word)) {
                    return false;
                }
            }
        }
        return true;
    }

    /// A ramp from the words the last frame ran to the design's, or a jump.
    void start(state& st) const noexcept {
        const std::uint32_t most   = detail::k_svf_max_ramp_frames;
        const std::uint32_t length = m_design.ramp_frames < most ? m_design.ramp_frames : most;
        if (length == 0 || !is_finite(st)) {
            settle(st);
            return;
        }
        const band_section<S>* const rows = m_design.filter.data();
        for (std::size_t i = 0; i < k_count; ++i) {
            detail::band_ramp<S>&       r   = st.ramp[i];
            const detail::band_words<S> now = detail::band_words_at(r, st.remaining);
            r.goal                          = detail::band_words_of(rows[i]);
            for (std::size_t w = 0; w < now.size(); ++w) {
                r.step[w] = (r.goal[w] - now[w]) / static_cast<S>(length);
            }
            for (std::size_t w = 0; w < r.floor.size(); ++w) {
                r.floor[w] = now[w] < r.goal[w] ? now[w] : r.goal[w];
            }
        }
        st.remaining = length;
    }

    /// `frames` frames of a running ramp, fewer than it has left, a band at a time.
    static void ramp(state& st, const S* in, S* out, std::size_t frames) noexcept {
        for (std::size_t b = 0; b < Bands; ++b) {
            std::array<detail::band_ramp<S>, Sections> r{};
            for (std::size_t s = 0; s < Sections; ++s) {
                r[s] = st.ramp[b * Sections + s];
            }
            std::array<detail::band_memory<S, Sections>, Ch> m    = st.ic[b];
            std::uint32_t                                    left = st.remaining;
            for (std::size_t f = 0; f < frames; ++f) {
                --left;
                std::array<band_section<S>, Sections> words{};
                for (std::size_t s = 0; s < Sections; ++s) {
                    words[s] = detail::band_section_of(detail::band_words_at(r[s], left));
                }
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[f * (Bands * Ch) + b * Ch + c] = detail::band_frame(words, m[c], in[f * Ch + c]);
                }
            }
            st.ic[b] = m;
        }
    }

    design_type m_design;
};


template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, redesign Redesign>
struct is_stage<filter_bank<S, Ch, Bands, Sections, Redesign>> : std::true_type {};

template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, redesign Redesign>
struct splits_into_bands<filter_bank<S, Ch, Bands, Sections, Redesign>> : std::integral_constant<std::size_t, Bands> {};


/// A bank holds a view where its design does.
template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, redesign Redesign>
struct holds_view<filter_bank<S, Ch, Bands, Sections, Redesign>> : holds_view<filter_bank_design<S, Bands, Sections>> {
};


CATENAE_END_NAMESPACE

#endif // CATENAE_FILTER_BANK_H
