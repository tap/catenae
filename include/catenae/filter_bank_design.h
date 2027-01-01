/// @file filter_bank_design.h
/// @brief The filter bank's designs: the words of a band-pass at each band of a list, from the
/// bands' centres and Qs in the stage's own type, as a table, held or viewed, alone or with the
/// length of a ramp.
///
/// A `filter_bank_spec` holds a list of bands in cycles per sample (`bands.h`) and how each is read,
/// `band_fit`. By `edges`, the default, an analyzer's, the band's two -3 dB edges are the two
/// frequencies whose geometric mean is the centre and whose difference is the centre over Q, each
/// taken through the tangent, so they fall where the list puts them at any rate. An edge that would
/// pass 0.49 of the rate is held there, whichever band's it is, so one type serves a list at 44.1
/// and at 48 kHz; nothing says so, and the band reads low. By `centre`, a vocoder's, the peak is on
/// the centre and the Q is the analogue prototype's.
///
/// A band is a Butterworth low-pass of `Sections` poles taken to a band-pass (Oppenheim and Schafer,
/// "Discrete-Time Signal Processing", 3rd ed., 7.2, has the prototype and the bilinear map): the
/// roots r of `s^2 - p d s + 1` for each of its poles p, d the band's width over its centre, each a
/// section at the corner `g |r|` of damping `-2 Re(r) / |r|`, its band node scaled by `d / |r|`, so
/// the band's peak is 0 dB. A section holds five words, `g`, `k`, `m1`, `a1` and `a2`. A
/// `filter_bank_table` owns the words of every section, storage of any size, which a generator writes
/// as a constant and a mailbox carries. A `filter_bank_design`, what the stage is configured by,
/// holds them by value where that table is at most the 512 bytes a configuration may be, and views a
/// table its caller keeps beyond; the type decides which, and a design that views crosses no
/// mailbox. The moving form's, `ramped_filter_bank_design`, is that design and `ramp_frames`, always
/// written, where 0 is a jump; what leaves the length out does not compile, and a type trait does
/// not see that.
///
/// The latency is the middle of the group delays the bands have across their own pass bands, at the
/// centre, the edges and 63 frequencies between, and half their spread: no band's own, and each end
/// within a 650th of the words' own, or the middle's last bit in `float` where that is more. The
/// tails are the slowest band's, each band's the sum of its sections', as `svf_design` states them.
/// `from_spec()` is for outside the audio path and works in the stage's type, so a `float` design
/// does nothing in `double`. Given a table it judges the whole spec before it writes a word, so a
/// refusal leaves the table as it was; a spec that is made writes every row, so no bank that views
/// the table runs during the call. It assumes that a viewed table outlives the design.
///
/// | Contract    |                                                                                                   |
/// |-------------|---------------------------------------------------------------------------------------------------|
/// | A spec      | `filter_bank_spec<S, Bands>`: `bands`, a centre in cycles per sample and a Q each; `fit`          |
/// | By default  | Bands bands of one width side by side from 50 Hz to 20 kHz at 48 kHz; one, the octave about 1 kHz |
/// | A design    | `filter_bank_design<S, Bands, Sections>`: `from_spec(spec)`, `from_spec(spec, table)` where it    |
/// |             | views, or `from_table(sections, numbers)`, a constant expression                                  |
/// | A ramped    | `ramped_filter_bank_design`: that and `ramp_frames`, the last argument of each, always written    |
/// | Held        | by value to 512 bytes: 24 sections in float and 12 in double; by view beyond                      |
/// | A table     | `filter_bank_table<S, Bands, Sections>`: the words and the numbers, owned, any size               |
/// | Sections    | 1 to 4 a band, a band-pass of twice that order; band b's section s at `b * Sections + s`          |
/// | Rejects     | `invalid_argument`: a centre or a Q not finite or not above 0; `out_of_range`: a Q under 1/16, by |
/// |             | its edges a centre at or past 0.49 of the rate, an edge or a corner outside S's frequencies, a    |
/// |             | damping outside 1/100 to 16, a ramp above 2^24 frames; `refused_band()` says which band           |
/// | Checks      | `from_table()`: `check::table_rejected` for words no bank runs: `a1` or `a2` further than 4       |
/// |             | epsilon of it from its row's, or a damping not within an eighth of its row's, among them          |
/// |             | and for a deviation or a residue not finite or below 0 by its bits; one of -0 is stated as 0      |
/// | Latency     | the middle and half the spread of the bands' delays, 66 frequencies a band                        |
/// | Tails       | the slowest band's, exact and practical; a running ramp is in neither                             |
/// | Formats     | float and double; a fixed-point stage converts to one of them and back                            |
/// | Contraction | `from_spec()` is compiled with it off                                                             |
/// | Limits      | a held band reads low; bands near Nyquist; a Q by the centre; tails longer than the decay         |
///
/// Its requirements, @reqref{CAT-FILTER-BANK-DESIGN-001} to @reqref{CAT-FILTER-BANK-DESIGN-032}, are
/// in `requirements/filter_bank_design.sdoc`, its limits @reqref{CAT-FILTER-BANK-DESIGN-023} to
/// @reqref{CAT-FILTER-BANK-DESIGN-031}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FILTER_BANK_DESIGN_H
#define CATENAE_FILTER_BANK_DESIGN_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/bands.h"
#include "catenae/check.h"
#include "catenae/detail/stated_bound.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/expected.h"
#include "catenae/made.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/svf_design.h"
#include "catenae/table_view.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// How a band's centre and its Q are read.
enum class band_fit : std::uint8_t {
    edges,  ///< the -3 dB edges are where the two put them, the upper one held at 0.49 of the rate
    centre, ///< the peak is on the centre and the Q is the prototype's; nothing is held
};


/// The highest upper edge of a band read by its edges, in cycles per sample: the S nearest 0.49,
/// 23,520 Hz at 48 kHz. One that would pass it is held here, and a centre that reaches it is refused.
template <typename S>
inline constexpr S filter_bank_highest_edge = static_cast<S>(0.49);


/// One section of one band: the three words a design gives and the two it derives.
template <typename S>
struct band_section {
    S g;  ///< the tangent of pi times the section's corner
    S k;  ///< its damping, 1 / Q
    S m1; ///< what its band node is scaled by
    S a1; ///< 1 / (1 + g (g + k))
    S a2; ///< g a1
};


/// What a bank reports of itself, of one width on every target, so that whether a design is held by
/// value is the same on all of them. A tail past 32 bits is 2^32 - 1, and a stage reports the largest
/// `std::size_t` for it.
struct filter_bank_numbers {
    float         nominal_latency;       ///< frames: the middle of the bands' delays in their pass bands
    float         latency_deviation;     ///< frames: half their spread
    std::uint32_t tail_frames;           ///< the slowest band's exact tail
    std::uint32_t practical_tail_frames; ///< its 120 dB
    float         flush_residue;         ///< a bound on any band's output after the exact tail
};


namespace detail {

    /// What no bank, spec or table compiles without, each with its own words.
    template <typename S, std::size_t Bands, std::size_t Sections = 1>
    struct filter_bank_checks {
        static_assert(is_sample_format<S>::value, "catenae: a filter bank's samples are float or double");
        static_assert(!is_sample_format<S>::value || std::is_same<S, float>::value || std::is_same<S, double>::value,
                      "catenae: a filter bank is float's or double's: in a fixed-point chain, convert to float or "
                      "double before it and back after its bands");
        static_assert(Bands >= 1, "catenae: a filter bank has a band or more");
        static_assert(Sections >= 1 && Sections <= 4, "catenae: a band of a filter bank has one section to four");

        static constexpr bool k_made = true; ///< named so that the assertions above are made
    };

    /// The lowest Q a band is asked for, at every count of sections.
    template <typename S>
    inline constexpr S k_band_q_low = static_cast<S>(0.0625);

    /// The bands of a default spec at 48 kHz: Bands of one ratio's width side by side from an edge at
    /// 50 Hz to one at 20 kHz. One is the octave about 1 kHz, since a band as wide as that has a
    /// damping no section holds.
    template <typename S, std::size_t Bands>
    constexpr normalized_bands<S, Bands> default_filter_bands() noexcept {
        const S width = Bands == 1 ? S{2} : band_nth_root(static_cast<S>(400), Bands); // an edge over the one below
        const S half  = band_root(width);
        const S low   = Bands == 1 ? static_cast<S>(1000) : static_cast<S>(50) * half;
        const S high  = Bands == 1 ? static_cast<S>(1000) : static_cast<S>(20000) / half;
        normalized_bands<S, Bands> out{};
        for (std::size_t b = 0; b < Bands; ++b) {
            // From the nearer end, as spaced_bands() counts, so that neither end drifts.
            const S hertz = 2 * b < Bands ? low * band_power(width, b) : high / band_power(width, Bands - 1 - b);
            out.centre[b] = hertz / static_cast<S>(48000);
            out.q[b]      = half / (width - S{1});
        }
        return out;
    }

    template <typename S, std::size_t Bands>
    inline constexpr normalized_bands<S, Bands> k_default_filter_bands = default_filter_bands<S, Bands>();

    /// What the compiled designer is asked.
    template <typename R>
    struct filter_bank_request {
        span<const R> centre;   ///< each band's, in cycles per sample
        span<const R> q;        ///< each band's
        std::size_t   sections; ///< a band's, 1 to 4
        band_fit      fit;      ///< how the two are read
    };

    /// What it answers of a spec: every band made, or the first one refused and why.
    struct filter_bank_answer {
        bool        made; ///< whether every band is
        status      why;  ///< the refusal's, read only where one is not
        std::size_t band; ///< the first band refused, or how many there are
    };

    // The compiled designer (src/filter_bank_design.cpp), in float and in double, each in its own type
    // throughout: the float one calls the maths library in single precision alone.

    /// The numbers of the bank `request` asks for and, where `rows` is not empty, its sections, band b's
    /// section s to `rows[b * sections + s]`, a band's once that band is made.
    filter_bank_answer filter_bank_designed(const filter_bank_request<float>& request, span<band_section<float>> rows,
                                            filter_bank_numbers& numbers) noexcept;
    filter_bank_answer filter_bank_designed(const filter_bank_request<double>& request, span<band_section<double>> rows,
                                            filter_bank_numbers& numbers) noexcept;

    /// Whether the word a table holds is the one its row derives, within four of the format's epsilon
    /// times it, 4 to 7 last bits: a table made under another compiler's contraction is taken.
    template <typename T>
    constexpr bool is_band_word(T held, T derived) noexcept {
        const T off = held > derived ? held - derived : derived - held;
        return off <= T{4} * std::numeric_limits<T>::epsilon() * derived;
    }

    /// Whether a section's words are ones a bank runs.
    template <typename T>
    constexpr bool band_section_accepted(const band_section<T>& s) noexcept {
        if (!svf_finite(s.g) || !svf_finite(s.k) || !svf_finite(s.m1) || !svf_finite(s.a1) || !svf_finite(s.a2)) {
            return false;
        }
        if (s.g < k_svf_g_low<T> || s.g > k_svf_g_high<T> || s.k < k_svf_k_low<T> || s.k > k_svf_k_high<T>) {
            return false;
        }
        const svf_pair<T> derived = svf_derived(s.g, s.k);
        return is_band_word(s.a1, derived[0]) && is_band_word(s.a2, derived[1]) && svf_damped(s.g, s.k, s.a1, s.a2);
    }

    /// Whether these are numbers a stage may report: finite, the latency's deviation and the residue
    /// not below 0, each by its bits (`detail/stated_bound.h`).
    constexpr bool filter_bank_numbers_accepted(const filter_bank_numbers& n) noexcept {
        return svf_finite(n.nominal_latency) && stated_bound_ok(n.latency_deviation)
               && stated_bound_ok(n.flush_residue);
    }

    /// A tail of 32 bits as a stage reports it.
    constexpr std::size_t filter_bank_tail(std::uint32_t frames) noexcept {
        return frames == std::numeric_limits<std::uint32_t>::max() ? std::numeric_limits<std::size_t>::max()
                                                                   : static_cast<std::size_t>(frames);
    }

} // namespace detail


/// What a bank's designer is asked for: its bands, in cycles per sample, and how each is read.
/// `filter_bank_spec<S, Bands>{}` is Bands bands of one width side by side from 50 Hz to 20 kHz at a
/// rate of 48 kHz, one band the octave about 1 kHz.
template <typename S, std::size_t Bands>
struct filter_bank_spec {
    static_assert(detail::filter_bank_checks<S, Bands>::k_made, "catenae: a filter bank's spec");

    using real = S; ///< the type its bands are in

    normalized_bands<S, Bands> bands = detail::k_default_filter_bands<S, Bands>; ///< each band's centre and Q
    band_fit                   fit   = band_fit::edges;                          ///< how the two are read

    /// A copy with these bands.
    constexpr filter_bank_spec with_bands(const normalized_bands<S, Bands>& value) const noexcept {
        return with(*this, &filter_bank_spec::bands, value);
    }

    /// A copy with this fit.
    constexpr filter_bank_spec with_fit(band_fit value) const noexcept {
        return with(*this, &filter_bank_spec::fit, value);
    }
};


/// A bank's words and its numbers, owned: plain storage of any size, which holds no view, so a
/// constant is in ROM and a mailbox carries one.
template <typename S, std::size_t Bands, std::size_t Sections = 1>
struct filter_bank_table {
    static_assert(detail::filter_bank_checks<S, Bands, Sections>::k_made, "catenae: a filter bank's table");

    using section_type = band_section<S>;                            ///< one section's words
    using rows_type    = std::array<section_type, Bands * Sections>; ///< every section's
    using spec_type    = filter_bank_spec<S, Bands>;                 ///< what it is made from

    rows_type           sections; ///< band b's section s at `b * Sections + s`
    filter_bank_numbers numbers;  ///< what a stage of it reports

    /// The table `spec` asks for, or the card's status. Outside the audio path.
    static expected<filter_bank_table, status> from_spec(const spec_type& spec) noexcept {
        filter_bank_table                table{};
        const detail::filter_bank_answer answer = designed(spec, table.sections, table.numbers);
        if (!answer.made) {
            return unexpected(answer.why);
        }
        return table;
    }

    /// The first band of `spec` that `from_spec()` refuses, or `Bands` where it refuses none. It
    /// designs the bands and keeps none, and puts no table on its caller's stack. Outside the audio
    /// path.
    static std::size_t refused_band(const spec_type& spec) noexcept {
        filter_bank_numbers numbers{};
        return designed(spec, {}, numbers).band;
    }

    /// The compiled designer over `spec`: its numbers, and its sections into `rows` where that is not
    /// empty.
    static detail::filter_bank_answer designed(const spec_type& spec, span<section_type> rows,
                                               filter_bank_numbers& numbers) noexcept {
        const detail::filter_bank_request<S> request = {spec.bands.centre, spec.bands.q, Sections, spec.fit};
        return detail::filter_bank_designed(request, rows, numbers);
    }
};


/// The words of a bank and the numbers a stage of them reports: the static form's design. A class,
/// not an aggregate: only `from_spec()` and `from_table()` produce one.
template <typename S, std::size_t Bands, std::size_t Sections = 1>
class filter_bank_design {
    static_assert(detail::filter_bank_checks<S, Bands, Sections>::k_made, "catenae: a filter bank's design");

  public:
    using real         = S;                                     ///< what its designer works in
    using table_type   = filter_bank_table<S, Bands, Sections>; ///< the words, owned
    using section_type = band_section<S>;                       ///< one section's words
    using rows_type    = typename table_type::rows_type;        ///< every section's
    using spec_type    = filter_bank_spec<S, Bands>;            ///< what it is made from

    static constexpr std::size_t section_count = Bands * Sections; ///< how many sections

    /// Whether the sections are held, and not viewed: whether their table is within what a
    /// configuration may be.
    static constexpr bool holds_by_value = sizeof(table_type) <= max_configuration_bytes;

    /// What it holds: the sections, or a view of the caller's.
    using rows_holder = std::conditional_t<holds_by_value, rows_type, table_view<section_type, section_count>>;

    /// The design `spec` asks for, its sections held, or the card's status. Outside the audio path.
    static expected<filter_bank_design, status> from_spec(const spec_type& spec) noexcept {
        if constexpr (holds_by_value) {
            const expected<table_type, status> table = table_type::from_spec(spec);
            if (!table) {
                return unexpected(table.error());
            }
            return filter_bank_design(table->sections, table->numbers);
        }
        else {
            static_assert(holds_by_value, "catenae: a filter bank's design this large views a table its caller keeps: "
                                          "from_spec(spec, table), or from_table(table.sections, table.numbers)");
            return unexpected(status::unsupported);
        }
    }

    /// A larger design, its sections written into `table`, which it views and its caller keeps, or the
    /// card's status, which leaves `table` as it was. The bands are designed twice, to judge the spec
    /// and to write it. Outside the audio path.
    static expected<filter_bank_design, status> from_spec(const spec_type&                  spec,
                                                          span<section_type, section_count> table) noexcept {
        if constexpr (!holds_by_value) {
            filter_bank_numbers              numbers{};
            const detail::filter_bank_answer judged = table_type::designed(spec, {}, numbers);
            if (!judged.made) {
                return unexpected(judged.why);
            }
            static_cast<void>(table_type::designed(spec, table, numbers));
            return filter_bank_design(rows_holder(table), numbers);
        }
        else {
            static_assert(!holds_by_value,
                          "catenae: a filter bank's design this small holds its sections: from_spec(spec)");
            return unexpected(status::unsupported);
        }
    }

    /// The design of a table, checked: each section's words, and the numbers its stage reports, its
    /// author's. Held, the sections are copied; viewed, they are the caller's, an lvalue that outlives
    /// the design. A table that fails does not initialise a constant; at run time it reaches the
    /// handler. The deviation and the residue are read by their bits, whatever the thread's
    /// flush-to-zero setting: a subnormal one below 0 is refused, one above 0 is stated as given,
    /// and -0 is stated as 0.
    static constexpr filter_bank_design from_table(const rows_holder&         sections,
                                                   const filter_bank_numbers& numbers) noexcept {
        bool ok = detail::filter_bank_numbers_accepted(numbers);
        for (std::size_t i = 0; i < section_count; ++i) {
            ok = ok && detail::band_section_accepted(sections[i]);
        }
        check_always(ok, check::table_rejected);
        return filter_bank_design(sections, numbers, detail::from_a_table{});
    }

    /// The first section; band b's section s is at `b * Sections + s`.
    constexpr const section_type* data() const noexcept {
        return m_sections.data();
    }

    /// Band `band`'s section `s`, below `Bands` and `Sections`.
    constexpr const section_type& section(std::size_t band, std::size_t s) const noexcept {
        return m_sections[band * Sections + s];
    }

    /// The stored numbers.
    constexpr const filter_bank_numbers& numbers() const noexcept {
        return m_numbers;
    }

    /// `{nominal, deviation}`, in frames.
    constexpr stage_latency latency() const noexcept {
        return {m_numbers.nominal_latency, m_numbers.latency_deviation};
    }

    /// The slowest band's exact tail, in frames.
    constexpr std::size_t tail_frames() const noexcept {
        return detail::filter_bank_tail(m_numbers.tail_frames);
    }

    /// The slowest band's practical tail, in frames.
    constexpr std::size_t practical_tail_frames() const noexcept {
        return detail::filter_bank_tail(m_numbers.practical_tail_frames);
    }

    /// The residue bound of any band after the exact tail.
    constexpr float flush_residue() const noexcept {
        return m_numbers.flush_residue;
    }

  private:
    constexpr filter_bank_design(const rows_holder& sections, const filter_bank_numbers& numbers) noexcept
    : m_sections(sections)
    , m_numbers(numbers) {}

    /// A table's design: the same, the deviation and the residue stated by `stated_bound()` where it stands.
    constexpr filter_bank_design(const rows_holder& sections, const filter_bank_numbers& numbers,
                                 detail::from_a_table) noexcept
    : filter_bank_design(sections, numbers) {
        detail::state_bounds(m_numbers);
    }

    rows_holder         m_sections;
    filter_bank_numbers m_numbers;
};


/// The moving form's design: the static form's and the frames a stage takes to reach it. It has
/// constructors, where an aggregate would take `{filter}` and make the length 0.
template <typename S, std::size_t Bands, std::size_t Sections = 1>
struct ramped_filter_bank_design {
    using filter_type  = filter_bank_design<S, Bands, Sections>; ///< the words ramped to
    using table_type   = typename filter_type::table_type;       ///< the words, owned
    using section_type = typename filter_type::section_type;     ///< one section's words
    using spec_type    = typename filter_type::spec_type;        ///< what the filter is made from
    using rows_holder  = typename filter_type::rows_holder;      ///< the sections, or a view of the caller's

    static constexpr bool holds_by_value = filter_type::holds_by_value; ///< as the filter does

    filter_type   filter;      ///< where a ramp goes
    std::uint32_t ramp_frames; ///< how long it takes: 0 jumps, and more than 2^24 runs as 2^24

    /// This filter, reached over `frames`.
    constexpr ramped_filter_bank_design(const filter_type& to, std::uint32_t frames) noexcept
    : filter(to)
    , ramp_frames(frames) {}

    /// A filter alone is no design of this form: this constructor is here to say so.
    template <typename Never = void>
    constexpr ramped_filter_bank_design(const filter_type& to) noexcept
    : ramped_filter_bank_design(to, 0) {
        static_assert(
            sizeof(Never*) == 0,
            "catenae: a filter bank that ramps takes its ramp's length: write {filter, ramp_frames}; 0 jumps");
    }

    /// The design `spec` asks for at this length, its sections held: the filter's status, and
    /// `out_of_range` for more than 2^24 frames. Outside the audio path.
    static expected<ramped_filter_bank_design, status> from_spec(const spec_type& spec, std::uint32_t frames) noexcept {
        if constexpr (holds_by_value) {
            if (frames > detail::k_svf_max_ramp_frames) {
                return unexpected(status::out_of_range);
            }
            return made<ramped_filter_bank_design>(filter_type::from_spec(spec), frames);
        }
        else {
            static_assert(holds_by_value, "catenae: a filter bank's design this large views a table its caller keeps: "
                                          "from_spec(spec, table, ramp_frames)");
            return unexpected(status::unsupported);
        }
    }

    /// The length is written: this overload is here to say so.
    template <typename Never = void>
    static expected<ramped_filter_bank_design, status> from_spec(const spec_type&) noexcept {
        static_assert(sizeof(Never*) == 0,
                      "catenae: a filter bank that ramps takes its ramp's length: write from_spec(spec, ramp_frames), "
                      "or from_spec(spec, table, ramp_frames) where its design views a table; 0 jumps");
        return unexpected(status::unsupported);
    }

    /// A larger design at this length, its sections written into `table`, which it views and its
    /// caller keeps. A refusal, the length's among them, leaves `table` as it was. Outside the audio
    /// path.
    static expected<ramped_filter_bank_design, status>
    from_spec(const spec_type& spec, span<section_type, Bands * Sections> table, std::uint32_t frames) noexcept {
        if constexpr (!holds_by_value) {
            if (frames > detail::k_svf_max_ramp_frames) {
                return unexpected(status::out_of_range);
            }
            return made<ramped_filter_bank_design>(filter_type::from_spec(spec, table), frames);
        }
        else {
            static_assert(!holds_by_value, "catenae: a filter bank's design this small holds its sections: "
                                           "from_spec(spec, ramp_frames)");
            return unexpected(status::unsupported);
        }
    }

    /// The length is written: this overload is here to say so.
    template <typename Never = void>
    static expected<ramped_filter_bank_design, status> from_spec(const spec_type&,
                                                                 span<section_type, Bands * Sections>) noexcept {
        static_assert(sizeof(Never*) == 0, "catenae: a filter bank that ramps takes its ramp's length: write "
                                           "from_spec(spec, table, ramp_frames); 0 jumps");
        return unexpected(status::unsupported);
    }

    /// The design of a table at this length, checked as the filter's is, its length at most 2^24.
    static constexpr ramped_filter_bank_design
    from_table(const rows_holder& sections, const filter_bank_numbers& numbers, std::uint32_t frames) noexcept {
        check_always(frames <= detail::k_svf_max_ramp_frames, check::table_rejected);
        return ramped_filter_bank_design(filter_type::from_table(sections, numbers), frames);
    }

    /// The length is written: this overload is here to say so.
    template <typename Never = void>
    static constexpr ramped_filter_bank_design from_table(const rows_holder&         sections,
                                                          const filter_bank_numbers& numbers) noexcept {
        static_assert(sizeof(Never*) == 0, "catenae: a filter bank that ramps takes its ramp's length: write "
                                           "from_table(sections, numbers, ramp_frames); 0 jumps");
        return from_table(sections, numbers, 0);
    }

    /// A copy with this `filter`.
    constexpr ramped_filter_bank_design with_filter(const filter_type& value) const noexcept {
        return ramped_filter_bank_design(value, ramp_frames);
    }

    /// A copy with this `ramp_frames`.
    constexpr ramped_filter_bank_design with_ramp_frames(std::uint32_t value) const noexcept {
        return ramped_filter_bank_design(filter, value);
    }
};


/// A design past 512 bytes views its caller's table, so a mailbox refuses it; its table crosses one.
template <typename S, std::size_t Bands, std::size_t Sections>
struct holds_view<filter_bank_design<S, Bands, Sections>>
: std::bool_constant<!filter_bank_design<S, Bands, Sections>::holds_by_value> {};


template <typename S, std::size_t Bands, std::size_t Sections>
struct holds_view<ramped_filter_bank_design<S, Bands, Sections>> : holds_view<filter_bank_design<S, Bands, Sections>> {
};


CATENAE_END_NAMESPACE

#endif // CATENAE_FILTER_BANK_DESIGN_H
