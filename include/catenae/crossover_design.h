/// @file crossover_design.h
/// @brief The crossover's designs: the words of each crossover of a tree, from their frequencies in
/// the stage's own type, and a checked table, alone or with the length of a ramp.
///
/// A `crossover_spec` holds the N - 1 frequencies that divide N bands, ascending, in cycles per
/// sample; `from_bands()` takes a list of bands (`bands.h`), which cross at the geometric means of
/// their centres. A `crossover_design` holds each crossover's `g`, the tangent of its corner, and
/// `a1` and `a2` for each pair of poles of the order's Butterworth, whose `k` is a constant of the
/// order and is in no design; and the numbers its stage reports. It is made by a designer that works
/// in the stage's type, so a `float` design does nothing in `double`; one in Q4.27 is made in `float`,
/// each `g` rounded once to Q5.26 and `a1` and `a2` derived from that word in integers, as a table's
/// are. The design of the static form is that alone and knows nothing of a ramp. The moving form's,
/// `ramped_crossover_design`, is that design and `ramp_frames`, always written: `from_spec(spec,
/// ramp_frames)`, `from_table(g, numbers, ramp_frames)` or `{filter, ramp_frames}`, where 0 is a jump
/// and what leaves the length out does not compile. A type trait does not see that refusal:
/// `std::is_constructible` says that a moving design is made from a filter alone.
///
/// The latency is that of the bands' sum, the product of the crossovers' all-passes: its group delay
/// at DC, and its largest departure at Nyquist and at quarter octaves two octaves either side of each
/// crossover. Between those points it departs by a little more, and with a corner high up it is
/// largest a little above that corner, at the top of the spectrum. The tails and the residue are the
/// longest band's, by a bound: from each section's decay, its transition's powers and what the
/// sections before it feed it, a recurrence of at most 64 passes; and, for what a flushed value
/// leaves, from the most the rest of the path makes of a bounded input (F. Carlson, "Une inegalite",
/// Arkiv for Matematik, Astronomi och Fysik 25B, 1934). In Q4.27 the exact tail is the frames from a
/// state's limit, 180 full scales, to a 1,024th of the sample's last bit, and the residue the most a
/// band's integer can then be, by the kernel's roundings and what the states still hold: 0 where that
/// is under half the last bit. They are the design's alone, so a running ramp is in none of them.
///
/// `from_spec()` is for outside the audio path: it calls the maths library, and nearly all of its
/// cost is the numbers, which `run` does not read, so a host that turns a knob makes its designs on
/// another thread and posts them. Its stack holds 44 bytes in `float` and Q4.27 and 88 in `double` for
/// each section of the longest band's path. `from_table()` calls nothing and is a constant expression; it
/// derives the other words and checks what `from_spec()` checks of them, and the numbers are its
/// author's. A host that keeps one set of numbers for a range of corners needs the most any design
/// in the range reports: with two bands, the larger of what the range's two ends report; with more,
/// a design between them can report more, a Limit. A length past 2^24 is refused by both makers;
/// written into a design by hand it runs as 2^24. It assumes nothing of its caller but that
/// `from_spec()` is called outside the audio path.
///
/// | Contract    |                                                                                                   |
/// |-------------|---------------------------------------------------------------------------------------------------|
/// | A spec      | `crossover_spec<S, Bands>`: `Bands - 1` frequencies, ascending, in cycles per sample              |
/// | By default  | Bands bands log-evenly from 100 Hz to 10 kHz at 48 kHz, two crossing at 1 kHz                     |
/// | A design    | `crossover_design<S, Bands, Order>`, made by `from_spec()` or `from_table()` only                 |
/// | A ramped    | `ramped_crossover_design<S, Bands, Order>`: that design and `ramp_frames`, which is always written |
/// | Words       | a crossover's `g`, then `a1` and `a2` a pair: three at order 4, five at order 8; in Q4.27 int32,  |
/// |             | `g` Q5.26 and the pairs Q1.30                                                                     |
/// | Bands       | 2 to 16                                                                                           |
/// | Orders      | 4 and 8, Linkwitz-Riley of 24 and 48 dB an octave                                                 |
/// | Frequencies | `svf_min_frequency<S>` to `crossover_max_frequency<S>`, 0.49 cycles per sample                    |
/// | Rejects     | `invalid_argument`: not finite, not ascending; `out_of_range`: a corner outside those, two of one |
/// |             | `g`, a ramp above 2^24 frames; a table by the same rules, `check::table_rejected`                 |
/// | Latency     | the sum's group delay at DC, and its largest departure over the stated points                     |
/// | Tails       | the longest band's, exact and practical, bounds; a running ramp is in neither                     |
/// | Formats     | float, double and q4_27, whose spec is in float; a q15 or q31 chain converts to q4_27 and back    |
/// | Contraction | `from_spec()` is compiled with it off; `from_table()` derives `a1` under its caller's flags, but  |
/// |             | in Q4.27 in integers, which no flag moves                                                         |
/// | Limits      | the deviation between its points; tails longer than the decay; numbers over a range of corners    |
///
/// Its requirements, @reqref{CAT-CROSSOVER-DESIGN-001} to @reqref{CAT-CROSSOVER-DESIGN-031}, are in
/// `requirements/crossover_design.sdoc`, its limits @reqref{CAT-CROSSOVER-DESIGN-023} to
/// @reqref{CAT-CROSSOVER-DESIGN-026} and @reqref{CAT-CROSSOVER-DESIGN-031}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_CROSSOVER_DESIGN_H
#define CATENAE_CROSSOVER_DESIGN_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/bands.h"
#include "catenae/check.h"
#include "catenae/detail/crossover_kernel.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/expected.h"
#include "catenae/made.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/svf_design.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// The highest corner a crossover in S takes, in cycles per sample and the type its designer works in:
/// the number of that type nearest 0.49, 23,520 Hz at 48 kHz. The next above it is refused. A corner nearer Nyquist
/// splits nothing off a programme, and what a section's memory is left at, which a step or a ramp starts from, grows
/// with its `g`.
template <typename S>
inline constexpr detail::svf_real_t<S> crossover_max_frequency = static_cast<detail::svf_real_t<S>>(0.49);


namespace detail {

    /// Whether the library has crossovers in S: `float`, `double` and `q4_27`, whose 16 full scales hold
    /// a band that passes 1.
    template <typename S>
    constexpr bool crossover_has_format() noexcept {
        return std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q4_27>::value;
    }

    /// The kernel of a crossover in S, or float's where S is no format, which the checks below refuse: so
    /// that they print alone.
    template <typename S, std::size_t Bands, std::size_t Order>
    using crossover_kernel_for =
        crossover_kernel<std::conditional_t<is_sample_format<S>::value, S, float>, Bands, Order>;

    /// What no crossover, spec or design of one compiles without, each with its own words.
    template <typename S, std::size_t Bands>
    struct crossover_bands_checks {
        static_assert(is_sample_format<S>::value,
                      "catenae: a crossover's samples are float or double, or q4_27 in fixed point");
        static_assert(!is_sample_format<S>::value || crossover_has_format<S>(),
                      "catenae: a crossover in fixed point is Q4.27's: in a chain of q15 or q31, convert to q4_27 "
                      "before it and back after its bands");
        static_assert(Bands >= k_crossover_min_bands, "catenae: a crossover has two bands or more");
        static_assert(Bands <= k_crossover_max_bands, "catenae: a crossover has at most 16 bands");

        static constexpr bool k_made = true; ///< named so that the assertions above are made
    };

    /// The same of a crossover's order, and all of the above.
    template <typename S, std::size_t Bands, std::size_t Order>
    struct crossover_checks : crossover_bands_checks<S, Bands> {
        static_assert(Order >= 1 && Order <= k_butterworth_orders, "catenae: a crossover's order is 1 to 16");
        static_assert(std::is_same<S, q4_27>::value || Order < 1 || Order > k_butterworth_orders
                          || crossover_has_order(Order),
                      "catenae: a crossover is of order 4 or 8, 24 or 48 dB an octave: the library has no other yet");
        static_assert(!std::is_same<S, q4_27>::value || Order < 1 || Order > k_butterworth_orders
                          || crossover_has_order(Order),
                      "catenae: a crossover in Q4.27 is of order 4 or 8, 24 or 48 dB an octave: the library has no "
                      "other there yet");
    };

    /// The crossovers of a default spec: those of Bands bands spaced log-evenly from 100 Hz to 10
    /// kHz, at 48 kHz.
    template <typename R, std::size_t Bands>
    constexpr std::array<R, Bands - 1> default_crossovers() noexcept {
        const auto hertz = crossover_frequencies(*spaced_bands<Bands>(static_cast<R>(100), static_cast<R>(10000)));
        std::array<R, Bands - 1> out{};
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            out[s] = hertz[s] / static_cast<R>(48000);
        }
        return out;
    }

    template <typename R, std::size_t Bands>
    inline constexpr std::array<R, Bands - 1> k_default_crossovers = default_crossovers<R, Bands>();

    /// The least `g` a design in S holds, in its words: `svf`'s.
    template <typename S>
    constexpr svf_word_t<S> crossover_g_low() noexcept {
        if constexpr (format_traits<S>::is_fixed_point) {
            return svf_word_of(k_svf_g_low<S>);
        }
        else {
            return k_svf_g_low<S>;
        }
    }

    // The compiled designer (src/crossover_design.cpp), in float and in double, each in its own type
    // throughout: the float one calls the maths library in single precision alone.

    /// The words of the crossovers at `frequency`, ascending, each `1 + 2 * ks.size()` of `words`,
    /// and the numbers of those words; or the status of the card. `ks` are the `k` of the split's
    /// Butterworth, the sharpest last, and `path` is scratch, one for each section of the longest
    /// band's path. The third is Q4.27's: float's, its words and its `ks` the fixed kernel's.
    expected<svf_numbers, status> crossover_designed(span<const float> frequency, span<const float> ks,
                                                     span<float> words, span<crossover_section<float>> path) noexcept;
    expected<svf_numbers, status> crossover_designed(span<const double> frequency, span<const double> ks,
                                                     span<double> words, span<crossover_section<double>> path) noexcept;
    expected<svf_numbers, status> crossover_designed(span<const float> frequency, span<const std::int32_t> ks,
                                                     span<std::int32_t>             words,
                                                     span<crossover_section<float>> path) noexcept;

} // namespace detail


/// What a crossover's designer is asked for: the frequencies that divide its bands.
/// `crossover_spec<S, Bands>{}` is Bands bands spaced log-evenly from 100 Hz to 10 kHz at a rate of
/// 48 kHz, two bands crossing at 1 kHz.
template <typename S, std::size_t Bands>
struct crossover_spec {
    static_assert(detail::crossover_bands_checks<S, Bands>::k_made, "catenae: a crossover's spec");

    using real = detail::svf_real_t<S>; ///< the type its frequencies are in: float's for q4_27

    std::array<real, Bands - 1> frequency = detail::k_default_crossovers<real, Bands>; ///< ascending, cycles per sample

    /// The spec whose bands are the list's: neighbours cross at the geometric mean of their centres.
    static constexpr crossover_spec from_bands(const normalized_bands<real, Bands>& list) noexcept {
        return crossover_spec{crossover_frequencies(list)};
    }

    /// A copy with these frequencies.
    constexpr crossover_spec with_frequency(const std::array<real, Bands - 1>& value) const noexcept {
        return with(*this, &crossover_spec::frequency, value);
    }

    /// A copy with this frequency at crossover `split`, 0 the lowest, which the audit level checks is
    /// below `Bands - 1`.
    constexpr crossover_spec with_frequency(std::size_t split, real value) const noexcept {
        check_audit(split + 1 < Bands, check::index_out_of_range);
        crossover_spec copy   = *this;
        copy.frequency[split] = value;
        return copy;
    }
};


/// The words of `Bands - 1` crossovers and the numbers a stage of them reports: the static form's
/// design. A class, not an aggregate: only `from_spec()` and `from_table()` produce one.
template <typename S, std::size_t Bands, std::size_t Order = 4>
class crossover_design {
    static_assert(detail::crossover_checks<S, Bands, Order>::k_made, "catenae: a crossover's design");

    using kernel_type = detail::crossover_kernel_for<S, Bands, Order>;
    using word_type   = typename kernel_type::word_type;

  public:
    using real                          = detail::svf_real_t<S>;            ///< what its designer works in
    using spec_type                     = crossover_spec<S, Bands>;         ///< what it is made from
    using words_type                    = typename kernel_type::words_type; ///< every crossover's words
    using gs_type                       = typename kernel_type::gs_type;    ///< every crossover's `g`
    static constexpr std::size_t splits = Bands - 1;                        ///< how many crossovers

    /// The design `spec` asks for, or the card's status. Outside the audio path.
    static expected<crossover_design, status> from_spec(const spec_type& spec) noexcept {
        constexpr std::size_t                each = 1 + 2 * kernel_type::k_pairs;
        std::array<word_type, splits * each> flat{};
        std::array<detail::crossover_section<real>, detail::crossover_longest_path(Order, 0, splits)> path{};
        const expected<svf_numbers, status> numbers = detail::crossover_designed(
            span<const real>(spec.frequency), span<const word_type>(detail::k_crossover_ks<S, Order>),
            span<word_type>(flat), span<detail::crossover_section<real>>(path));
        if (!numbers) {
            return unexpected(numbers.error());
        }
        words_type words{};
        for (std::size_t s = 0; s < splits; ++s) {
            for (std::size_t i = 0; i < each; ++i) {
                words[s][i] = flat[s * each + i];
            }
        }
        return crossover_design(words, *numbers);
    }

    /// The design of a table, checked: each crossover's `g`, ascending, in Q4.27 as a Q5.26 word, and
    /// the numbers its stage reports, its author's. The other words are derived here. A table that fails does not
    /// initialise a constant; at run time it reaches the handler.
    static constexpr crossover_design from_table(const gs_type& g, const svf_numbers& numbers) noexcept {
        words_type words{};
        bool       ok = detail::svf_finite_number(numbers.nominal_latency)
                  && detail::svf_finite_number(numbers.latency_deviation)
                  && detail::svf_finite_number(numbers.flush_residue);
        word_type below = word_type{0};
        for (std::size_t s = 0; s < splits; ++s) {
            ok = ok
                 && detail::crossover_accepted(g[s], below, detail::crossover_g_low<S>(),
                                               detail::k_crossover_ks<S, Order>.data(), kernel_type::k_pairs,
                                               words[s].data());
            below = g[s];
        }
        check_always(ok, check::table_rejected);
        return crossover_design(words, numbers);
    }

    /// Every crossover's words, ascending: `g`, then each pair's `a1` and `a2`.
    constexpr const words_type& words() const noexcept {
        return m_words;
    }

    /// Every crossover's `g`, ascending.
    constexpr gs_type g() const noexcept {
        gs_type out{};
        for (std::size_t s = 0; s < splits; ++s) {
            out[s] = m_words[s][0];
        }
        return out;
    }

    /// The stored numbers.
    constexpr const svf_numbers& numbers() const noexcept {
        return m_numbers;
    }

    /// `{nominal, deviation}` of the bands' sum, in frames.
    constexpr stage_latency latency() const noexcept {
        return {m_numbers.nominal_latency, m_numbers.latency_deviation};
    }

    /// The longest band's exact tail, in frames.
    constexpr std::size_t tail_frames() const noexcept {
        return m_numbers.tail_frames;
    }

    /// The longest band's practical tail, in frames.
    constexpr std::size_t practical_tail_frames() const noexcept {
        return m_numbers.practical_tail_frames;
    }

    /// The residue bound of any band after the exact tail.
    constexpr float flush_residue() const noexcept {
        return m_numbers.flush_residue;
    }

  private:
    constexpr crossover_design(const words_type& words, const svf_numbers& numbers) noexcept
    : m_words(words)
    , m_numbers(numbers) {}

    words_type  m_words;
    svf_numbers m_numbers;
};


/// The moving form's design: the static form's and the frames a stage takes to reach it. It has
/// constructors, where an aggregate would take `{filter}` and make the length 0.
template <typename S, std::size_t Bands, std::size_t Order = 4>
struct ramped_crossover_design {
    using filter_type = crossover_design<S, Bands, Order>; ///< the words ramped to
    using spec_type   = crossover_spec<S, Bands>;          ///< what the filter is made from
    using gs_type     = typename filter_type::gs_type;     ///< every crossover's `g`

    filter_type   filter;      ///< where a ramp goes
    std::uint32_t ramp_frames; ///< how long it takes: 0 jumps, and more than 2^24 runs as 2^24

    /// This filter, reached over `frames`.
    constexpr ramped_crossover_design(const filter_type& to, std::uint32_t frames) noexcept
    : filter(to)
    , ramp_frames(frames) {}

    /// A filter alone is no design of this form: this constructor is here to say so.
    template <typename Never = void>
    constexpr ramped_crossover_design(const filter_type& to) noexcept
    : ramped_crossover_design(to, 0) {
        static_assert(sizeof(Never*) == 0,
                      "catenae: a crossover that ramps takes its ramp's length: write {filter, ramp_frames}; 0 jumps");
    }

    /// The design `spec` asks for at this length: the filter's status, and `out_of_range` for more
    /// than 2^24 frames. Outside the audio path.
    static expected<ramped_crossover_design, status> from_spec(const spec_type& spec, std::uint32_t frames) noexcept {
        if (frames > detail::k_svf_max_ramp_frames) {
            return unexpected(status::out_of_range);
        }
        return made<ramped_crossover_design>(filter_type::from_spec(spec), frames);
    }

    /// The length is written: this overload is here to say so.
    template <typename Never = void>
    static expected<ramped_crossover_design, status> from_spec(const spec_type& spec) noexcept {
        static_assert(
            sizeof(Never*) == 0,
            "catenae: a crossover that ramps takes its ramp's length: write from_spec(spec, ramp_frames); 0 jumps");
        return from_spec(spec, 0);
    }

    /// The design of a table at this length, checked as the filter's is, its length at most 2^24.
    static constexpr ramped_crossover_design from_table(const gs_type& g, const svf_numbers& numbers,
                                                        std::uint32_t frames) noexcept {
        check_always(frames <= detail::k_svf_max_ramp_frames, check::table_rejected);
        return ramped_crossover_design(filter_type::from_table(g, numbers), frames);
    }

    /// The length is written: this overload is here to say so.
    template <typename Never = void>
    static constexpr ramped_crossover_design from_table(const gs_type& g, const svf_numbers& numbers) noexcept {
        static_assert(sizeof(Never*) == 0, "catenae: a crossover that ramps takes its ramp's length: write "
                                           "from_table(g, numbers, ramp_frames); 0 jumps");
        return from_table(g, numbers, 0);
    }

    /// A copy with this `filter`.
    constexpr ramped_crossover_design with_filter(const filter_type& value) const noexcept {
        return ramped_crossover_design(value, ramp_frames);
    }

    /// A copy with this `ramp_frames`.
    constexpr ramped_crossover_design with_ramp_frames(std::uint32_t value) const noexcept {
        return ramped_crossover_design(filter, value);
    }
};


CATENAE_END_NAMESPACE

#endif // CATENAE_CROSSOVER_DESIGN_H
