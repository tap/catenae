// Copyright 2026 Timothy Place

/// @file filter_bank.h
/// @brief `filter_bank<S, Ch, Bands, Sections, Redesign>`: a band-pass at each band of a list, the
/// bands side by side on its output port; with its spec, its table and its design (the design's MB2,
/// MB5, MB6, MB12 and MB13).
///
/// Throwaway (docs/sketches/multiband). A filter bank reads `port<S, Ch>` and writes
/// `port<S, Bands * Ch>`, band b's channel c at `b * Ch + c`: each band the input through a
/// Butterworth band-pass of order `2 * Sections`, `Sections` state-variable sections read at their
/// band node (sketch/nodes.h), each scaled by a mix of its own so that the band's peak is 0 dB. It
/// is an analysis bank: its bands overlap as Butterworth skirts do and do not sum to its input; a
/// split that sums is the crossover's.
///
/// A band is a centre and a Q, one row of the seam's list (sketch/bands.h). `band_fit` says how the
/// two are read. `edges`, the default, an RTA's: the band's two -3 dB edges are the two frequencies
/// whose geometric mean is the centre and whose difference is the centre over Q, each taken through
/// the tangent, so the edges fall where they are asked at any rate and the peak a little off the
/// centre near Nyquist. They are the list's own edges, `band_edges()`'s, where the list's centres are
/// evenly spaced in their logarithms; elsewhere a band is as wide as the list has it and its edges are
/// its own, even in ratio about its centre, which the list's are not.
/// `centre`, a vocoder's: the peak is on the centre and the Q is the prototype's, `g0 = tan(pi fc)`
/// and `d = 1 / Q`, which at one section is the cookbook's band-pass of 0 dB peak. Either way a band
/// is two numbers, `g0` and `d`, and its sections follow by the analogue low-pass to band-pass map,
/// `s -> (s^2 + 1) / (d s)`, of the Butterworth prototype's poles p, then the bilinear map
/// (Oppenheim and Schafer, "Discrete-Time Signal Processing", 7.2, for both ends): the roots r of
/// `s^2 - p d s + 1`, each a section of `g = g0 |r|`, `k = -2 Re(r) / |r|` and mix `d / |r|`.
///
/// The words. A section holds five, `g`, `k`, `m1`, `a1` and `a2`: `catenae::svf`'s seven less its
/// two mixes that are zero, so a frame divides nothing and a band is `svf` of the same words: the
/// same values and the same memory, and a zero of either sign (`svf` adds the products of its zero
/// mixes, which make a negative zero a positive one), where both are compiled with contraction
/// off, as catenae's battery pins its numbers. A
/// table of them, `filter_bank_table<S, Bands, Sections>`, is plain storage that owns its words,
/// any size: what the designer makes, what a generator writes into ROM and what a mailbox carries.
/// The stage's configuration is a `filter_bank_design`, which holds the table by value where the
/// table is at most the 512 bytes a stage may be (`holds_by_value`) and by view, of a table its
/// caller keeps, beyond, as `catenae::fir_design` and `catenae::mix_design` do; a design that views
/// says so (`catenae::holds_view`) and a mailbox refuses it, so a design that moves across threads
/// travels as its table and is taken up on the audio thread into storage that thread keeps.
///
/// Two forms, one template (redesign.h), the crossover's two. `redesign::steps`, the default: the
/// state is the sections' memory and nothing else and rests at zero, a call compares nothing, and a
/// design set between calls runs from the next frame over the memory the old one left, as
/// `catenae::biquad`'s does. Its `design_type` is `filter_bank_design`, which knows nothing of a
/// ramp. `redesign::ramps`: its `design_type` is `ramped_filter_bank_design`, that design and
/// `ramp_frames`, as `catenae::ramped_biquad_design` holds a `biquad_design`; the length is always
/// written, and 0 may be. It ramps three words a section, `g`, `k` and `m1`, by `catenae::svf`'s law:
/// a ramp starts in the first call of a frame or more whose design's words are not the ones the
/// state is going to, from the words the last frame ran, or from the design's the state was reset at
/// where none has run, so a design set and replaced before a frame ran is never ramped from, but for
/// the one it was reset at; a frame's word is the goal less the step times the frames left, `g` and
/// `k` not below the lower of their two ends, never accumulated; `a1` and `a2` are derived from it
/// each frame by the library's own function; a ramp's last frame is a frame at rest, run on the
/// design's own words; one count of frames serves every band; and a length of 0 is a jump, as is a
/// new design where a word the state holds is not finite. A new `ramp_frames` alone starts nothing.
///
/// A design past 512 bytes views a table its caller may write again, so what a ramp runs from and
/// goes to is the state's own copy, and a new design is noticed by its words: each call compares the
/// three words of every section with the state's goal. A table written again between two calls is
/// therefore a new design, ramped to like any other, whether `set_design()` was called or not, and
/// the same storage serves every design of a bank that ramps. The numbers a bank reports are its
/// design's, so they are the old ones until the design made with the new table is set. No table is
/// written while a call runs.
///
/// At rest, after a jump, at a ramp's last frame and after it the ramping form is the static form
/// bit for bit, outputs and memory, where both are compiled with contraction off, as catenae's core
/// and battery are. The loop at rest is out of line in each form, and a compiler may copy it, so
/// where it may fuse a multiply and an add nothing holds the two forms' bits together.
///
/// | Contract   |                                                                                          |
/// |------------|------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in; `port<S, Bands * Ch>` out, band b's channel c at `b * Ch + c`          |
/// | Ratio      | 1:1, not in place, input group 1                                                         |
/// | Configured | a `filter_bank_design<S, Bands, Sections>`, by value to 512 bytes and by view beyond;    |
/// |            | the ramping form a `ramped_filter_bank_design`, that and `ramp_frames`                   |
/// | Made by    | `from_spec(spec)`, `from_spec(spec, table)` where it views, or `from_table()`, checked;  |
/// |            | the ramping form each of them with `ramp_frames` last, which is always written           |
/// | Table      | a refused `from_spec(spec, table)` leaves `table` as it was; one that is made writes it, |
/// |            | so no bank that views `table` runs during the call                                       |
/// | Held       | by its edges, a band's upper edge past 0.49 of the rate stands there, whichever band it  |
/// |            | is, and nothing says so: the band is narrower than asked and reads noise low, by some    |
/// |            | 3 dB as its centre nears 0.49 (bank/README.md)                                           |
/// | Refused    | `invalid_argument`: a number not finite or not above 0; `out_of_range`: by its edges a   |
/// |            | centre at or past 0.49 of the rate, an edge or a section's corner outside the format's   |
/// |            | frequencies, a `k` outside 1/100 to 16, a ramp above 2^24 frames                         |
/// | A ramp     | 0 to 2^24 frames; a longer one written into a design by hand, `{filter, ramp_frames}` or |
/// |            | `with_ramp_frames()`, is refused by nothing and runs as 2^24                             |
/// | State      | two values a section, a channel and a band; at rest all zero (`rests_at_zero`). The      |
/// |            | ramping form's adds eight words a section and the frames left, and is reset              |
/// | Workspace  | none                                                                                     |
/// | Latency    | not exact: the middle of the bands' group delays across each band's own pass band, and   |
/// |            | half their spread, each the largest and the least of a scan of 66 frequencies a band:    |
/// |            | its centre, its edges and 63 between them                                                |
/// | Tail       | the slowest band's: each band's the sum of its sections', as `svf_design` gives them; in |
/// |            | either form the design's alone                                                           |
/// | Formats    | float and double                                                                         |
/// | Limits     | a design stepped under a signal clicks; a ramp takes the click first, and the loudness   |
/// |            | only where it is longer than a band's own memory, Q over its centre in frames; a running |
/// |            | ramp is in no tail; at two sections or more words between bands of unlike dampings can   |
/// |            | be louder than either, by some 10 dB for an octave at 125 Hz taken to a third at 8 kHz   |
/// |            | and by far more between bands further apart, so a far move goes through designs between, |
/// |            | even in the logarithms of centre and Q, one for each third of an octave and each over    |
/// |            | 480 frames or more, the whole over the band's memory where its Q or its centre falls;    |
/// |            | words of one Q by their centres are never louder; a held band reads low; bands near      |
/// |            | Nyquist; the lowest band's tail; a default spec of 600 bands or more is refused, of 424, |
/// |            | 300 and 230 at two, three and four sections (bank/README.md, "How loud a band is on the  |
/// |            | way")                                                                                    |
///
/// Of `catenae::detail` it names `svf_damped`, `svf_finite`, `k_svf_max_ramp_frames` and
/// `k_audit_level`, with the seam's names; `flush_to_zero_as_stated` is the library's own, public.

#ifndef SKETCH_FILTER_BANK_H
#define SKETCH_FILTER_BANK_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>

#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/expected.h"
#include "catenae/made.h"
#include "catenae/stage.h"
#include "catenae/table_view.h"
#include "sketch/bands.h"
#include "sketch/nodes.h"
#include "sketch/redesign.h"

namespace sketch {


    /// How a band's centre and Q are read.
    enum class band_fit : std::uint8_t {
        /// The band's two -3 dB edges are its row's: the two frequencies whose geometric mean is the
        /// centre and whose difference is the centre over Q, each taken through the tangent; an evenly
        /// spaced list's own edges. An RTA's fractional-octave band. An upper edge past
        /// `filter_bank_highest_edge` is held there.
        edges,
        /// The band's peak is on the centre and its Q is the prototype's: `g0 = tan(pi fc)`,
        /// `d = 1 / Q`. At one section the cookbook's band-pass of 0 dB peak; a vocoder's band.
        centre,
    };


    /// The highest upper edge a band read by its edges has, in cycles per sample: 0.49 of the rate, in
    /// either format. A band whose edge would pass it has it held there and its lower edge where the list
    /// puts it, so the band is narrower than its Q says; one whose centre is at or past it is refused.
    template <typename S>
    inline constexpr typename catenae::svf_spec<S>::real filter_bank_highest_edge =
        static_cast<typename catenae::svf_spec<S>::real>(0.49);


    /// The most frames a ramp takes, 2^24: a count a `float` holds exactly, `catenae::svf`'s own.
    inline constexpr std::uint32_t filter_bank_max_ramp_frames = catenae::detail::k_svf_max_ramp_frames;


    namespace detail {

        /// The bands a default spec holds, at 48 kHz: Bands of one ratio's width side by side from an
        /// edge at 50 Hz to one at 20 kHz, each centre its edges' geometric mean and each Q its own
        /// width's. One band is the octave about 1 kHz, a Q of the square root of 2: a band from 50 Hz
        /// to 20 kHz has a `k` of 20, past what one section holds.
        template <typename R, std::size_t Bands>
        constexpr normalized_bands<R, Bands> default_bands() noexcept {
            const R                    low   = static_cast<R>(50.0);
            const R                    ratio = Bands == 1 ? R{2} : band_nth_root(static_cast<R>(400.0), Bands);
            const R                    half  = band_root(ratio);
            normalized_bands<R, Bands> out{};
            for (std::size_t i = 0; i < Bands; ++i) {
                const R hertz = Bands == 1 ? static_cast<R>(1000.0) : low * half * band_power(ratio, i);
                out.centre[i] = hertz / static_cast<R>(48000.0);
                out.q[i]      = half / (ratio - R{1});
            }
            return out;
        }

    } // namespace detail


    /// What a bank's design is made from: the bands, in cycles per sample, and how each is read. A
    /// default spec is Bands bands of one width side by side from 50 Hz to 20 kHz at 48 kHz, one band
    /// the octave about 1 kHz.
    template <typename S, std::size_t Bands>
    struct filter_bank_spec {
        using real = typename catenae::svf_spec<S>::real; ///< the type the designer works in

        normalized_bands<real, Bands> bands = detail::default_bands<real, Bands>(); ///< each band's centre and Q
        band_fit                      fit   = band_fit::edges;                      ///< how a centre and a Q are read

        /// A copy with these `bands`.
        constexpr filter_bank_spec with_bands(const normalized_bands<real, Bands>& value) const noexcept {
            return catenae::with(*this, &filter_bank_spec::bands, value);
        }

        /// A copy with this `fit`.
        constexpr filter_bank_spec with_fit(band_fit value) const noexcept {
            return catenae::with(*this, &filter_bank_spec::fit, value);
        }
    };


    /// One section of one band: the five words a frame reads, or is checked by.
    template <typename T>
    struct band_section {
        T g;  ///< the tangent of pi times the section's corner
        T k;  ///< 1/Q of the section
        T m1; ///< what the band node is scaled by
        T a1; ///< 1 / (1 + g (g + k))
        T a2; ///< g a1
    };


    /// The numbers a bank reports, the same width on every target, so that whether a design is held
    /// by value does not depend on the target's `size_t`. A tail that does not fit 32 bits is 2^32 - 1
    /// and is reported as `size_t`'s largest.
    struct filter_bank_numbers {
        float         nominal_latency;       ///< frames: the middle of the bands' group delays in their pass bands
        float         latency_deviation;     ///< frames: half their spread
        std::uint32_t tail_frames;           ///< the exact tail of the slowest band
        std::uint32_t practical_tail_frames; ///< its 120 dB
        float         flush_residue;         ///< the bound after the exact tail
    };


    namespace detail {

        /// What the compiled designer is asked (bank/filter_bank_design.cpp).
        template <typename R>
        struct bank_request {
            const R*    centre;   ///< each band's centre, cycles per sample
            const R*    q;        ///< each band's Q
            std::size_t bands;    ///< how many bands
            std::size_t sections; ///< sections a band, 1 to 4
            band_fit    fit;      ///< how a centre and a Q are read
        };

        /// What it answers: made, or the status and the first band it refused.
        struct bank_outcome {
            bool            made;   ///< whether every band was designed
            catenae::status status; ///< why not; read only where it was not made
            std::size_t     band;   ///< the first band refused
        };

        // The compiled designer, in float and in double, each in its own type throughout: the
        // float one calls the maths library in single precision alone. `sections` takes
        // `bands * sections` rows, band b's section s at `b * sections + s`, a band's written once
        // that band is accepted; given null it judges the spec, states the numbers and writes
        // nothing.
        bank_outcome bank_designed(const bank_request<float>& request, band_section<float>* sections,
                                   filter_bank_numbers& numbers) noexcept;
        bank_outcome bank_designed(const bank_request<double>& request, band_section<double>* sections,
                                   filter_bank_numbers& numbers) noexcept;

        /// Whether a held word is its row's: within four of the format's last bits of the word the
        /// row derives, so that a table derived under another compiler's contraction is still taken.
        template <typename T>
        constexpr bool band_word_near(T held, T derived) noexcept {
            const T off = held > derived ? held - derived : derived - held;
            return off <= T{4} * std::numeric_limits<T>::epsilon() * derived;
        }

        /// Whether a section's words are ones a bank runs: every word finite, `g` and `k` in the
        /// kernel's bounds, and the held `a1` and `a2` the row's own and damped as the row asks.
        template <typename T>
        constexpr bool band_section_accepted(const band_section<T>& s) noexcept {
            if (!catenae::detail::svf_finite(s.g) || !catenae::detail::svf_finite(s.k)
                || !catenae::detail::svf_finite(s.m1) || !catenae::detail::svf_finite(s.a1)
                || !catenae::detail::svf_finite(s.a2)) {
                return false;
            }
            if (s.g < catenae::detail::k_svf_g_low<T> || s.g > catenae::detail::k_svf_g_high<T>
                || s.k < catenae::detail::k_svf_k_low<T> || s.k > catenae::detail::k_svf_k_high<T>) {
                return false;
            }
            const pair<T> derived = two_pole_derived(s.g, s.k);
            return band_word_near(s.a1, derived[0]) && band_word_near(s.a2, derived[1])
                   && catenae::detail::svf_damped(s.g, s.k, s.a1, s.a2);
        }

        /// Whether a bank's numbers are ones a stage may report.
        constexpr bool bank_numbers_accepted(const filter_bank_numbers& n) noexcept {
            return catenae::detail::svf_finite(n.nominal_latency) && catenae::detail::svf_finite(n.latency_deviation)
                   && catenae::detail::svf_finite(n.flush_residue) && n.latency_deviation >= 0.0f
                   && n.flush_residue >= 0.0f;
        }

        /// A tail held in 32 bits as a stage reports it.
        constexpr std::size_t bank_tail(std::uint32_t frames) noexcept {
            return frames == std::numeric_limits<std::uint32_t>::max() ? std::numeric_limits<std::size_t>::max()
                                                                       : static_cast<std::size_t>(frames);
        }

    } // namespace detail


    /// A bank's words, owned: `Bands * Sections` sections, band b's section s at `b * Sections + s`,
    /// and the numbers. Plain storage of any size, which holds no view: what the designer makes, what
    /// a generator writes as a constant, and what a mailbox carries from a control thread.
    template <typename S, std::size_t Bands, std::size_t Sections>
    struct filter_bank_table {
        static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                      "sketch: a filter bank is float's or double's");
        static_assert(Bands >= 1, "sketch: a filter bank has a band or more");
        static_assert(Sections >= 1 && Sections <= 4, "sketch: a band of a filter bank has 1 to 4 sections");

        using section_type = band_section<S>;                            ///< one section's words
        using rows_type    = std::array<section_type, Bands * Sections>; ///< every section
        using spec_type    = filter_bank_spec<S, Bands>;                 ///< what it is made from

        rows_type           sections; ///< band b's section s at `b * Sections + s`
        filter_bank_numbers numbers;  ///< what a stage of it reports

        /// The table `spec` asks for, or the designer's status. Outside the audio path.
        static catenae::expected<filter_bank_table, catenae::status> from_spec(const spec_type& spec) noexcept {
            filter_bank_table          table{};
            const detail::bank_outcome outcome = designed(spec, table.sections.data(), table.numbers);
            if (!outcome.made) {
                return catenae::unexpected(outcome.status);
            }
            return table;
        }

        /// The first band of `spec` the designer refuses, and `Bands` where it refuses none: which
        /// band a status of `from_spec()` is about. It designs the bands again and keeps none, so it
        /// puts no table on its caller's stack. Outside the audio path.
        static std::size_t refused_band(const spec_type& spec) noexcept {
            filter_bank_numbers        numbers{};
            const detail::bank_outcome outcome = designed(spec, nullptr, numbers);
            return outcome.made ? Bands : outcome.band;
        }

        /// The compiled designer over a spec: into `rows`, or, given null, into nothing.
        static detail::bank_outcome designed(const spec_type& spec, section_type* rows,
                                             filter_bank_numbers& numbers) noexcept {
            const detail::bank_request<S> request = {spec.bands.centre.data(), spec.bands.q.data(), Bands, Sections,
                                                     spec.fit};
            return detail::bank_designed(request, rows, numbers);
        }
    };


    /// What a bank is configured by: the table, held by value where it is at most the 512 bytes a
    /// stage's configuration may be and by view beyond, and the numbers. A class: only `from_spec()`
    /// and `from_table()` make one.
    template <typename S, std::size_t Bands, std::size_t Sections = 1>
    class filter_bank_design {
      public:
        using table_type   = filter_bank_table<S, Bands, Sections>; ///< the owned words
        using section_type = typename table_type::section_type;     ///< one section's words
        using rows_type    = typename table_type::rows_type;        ///< every section
        using spec_type    = typename table_type::spec_type;        ///< what it is made from

        static constexpr std::size_t bands         = Bands;            ///< how many bands
        static constexpr std::size_t sections      = Sections;         ///< sections a band
        static constexpr std::size_t section_count = Bands * Sections; ///< sections in all

        /// True when the sections are held by value, false when viewed: whether the table is within
        /// the bytes a stage may be.
        static constexpr bool holds_by_value = sizeof(table_type) <= catenae::max_configuration_bytes;

        /// What the design holds: the sections, or a view of the caller's.
        using rows_holder =
            std::conditional_t<holds_by_value, rows_type, catenae::table_view<section_type, section_count>>;

        /// A design held by value, from a spec, or the designer's status. Outside the audio path.
        static catenae::expected<filter_bank_design, catenae::status> from_spec(const spec_type& spec) noexcept {
            static_assert(holds_by_value, "sketch: a filter bank's design this large is a view of a table its caller "
                                          "keeps: from_spec(spec, table), or from_table() over a "
                                          "filter_bank_table's sections");
            const catenae::expected<table_type, catenae::status> table = table_type::from_spec(spec);
            if (!table) {
                return catenae::unexpected(table.error());
            }
            return filter_bank_design(table->sections, table->numbers);
        }

        /// A larger design, its sections written into `table`, which it views and its caller keeps,
        /// or the designer's status. The spec is judged whole before a word of `table` is written, so
        /// a refusal leaves `table` as it was, and a bank that still views it the bank it was; a spec
        /// that is made writes every row, so no bank that views `table` runs during the call. The
        /// bands are designed twice, once to judge and once to write. Outside the audio path.
        static catenae::expected<filter_bank_design, catenae::status>
        from_spec(const spec_type& spec, catenae::span<section_type, section_count> table) noexcept {
            static_assert(!holds_by_value, "sketch: a filter bank's design this small is held by value: "
                                           "from_spec(spec)");
            filter_bank_numbers        numbers{};
            const detail::bank_outcome judged = table_type::designed(spec, nullptr, numbers);
            if (!judged.made) {
                return catenae::unexpected(judged.status);
            }
            const detail::bank_outcome written = table_type::designed(spec, table.data(), numbers);
            if (!written.made) {
                return catenae::unexpected(written.status);
            }
            return filter_bank_design(catenae::table_view<section_type, section_count>(table), numbers);
        }

        /// A design from sections and numbers, checked: every word finite, `g` and `k` in the kernel's
        /// bounds, each section's `a1` and `a2` its row's own within four of the format's last bits
        /// and damped as the row asks, the numbers finite, the deviation and the residue not below 0.
        /// Held by value the sections are copied; viewed they are the caller's, an lvalue that
        /// outlives the design. A table that fails does not initialise a constant; at run time it reaches the
        /// handler.
        static constexpr filter_bank_design from_table(const rows_holder&         table,
                                                       const filter_bank_numbers& numbers) noexcept {
            bool ok = detail::bank_numbers_accepted(numbers);
            for (std::size_t i = 0; i < section_count; ++i) {
                ok = ok && detail::band_section_accepted(table[i]);
            }
            catenae::check_always(ok, catenae::check::table_rejected);
            return filter_bank_design(table, numbers);
        }

        /// The first section's words; band b's section s is at `b * Sections + s`.
        constexpr const section_type* data() const noexcept {
            return m_sections.data();
        }

        /// Band `band`'s section `section`.
        constexpr const section_type& section(std::size_t band, std::size_t section) const noexcept {
            return m_sections[band * Sections + section];
        }

        /// The stored numbers.
        constexpr const filter_bank_numbers& numbers() const noexcept {
            return m_numbers;
        }

        /// `{nominal, deviation}`, in frames.
        constexpr catenae::stage_latency latency() const noexcept {
            return {m_numbers.nominal_latency, m_numbers.latency_deviation};
        }

        /// The exact tail, in frames.
        constexpr std::size_t tail_frames() const noexcept {
            return detail::bank_tail(m_numbers.tail_frames);
        }

        /// The practical tail, in frames.
        constexpr std::size_t practical_tail_frames() const noexcept {
            return detail::bank_tail(m_numbers.practical_tail_frames);
        }

        /// The residue bound after the exact tail.
        constexpr float flush_residue() const noexcept {
            return m_numbers.flush_residue;
        }

      private:
        constexpr filter_bank_design(const rows_holder& table, const filter_bank_numbers& numbers) noexcept
        : m_sections(table)
        , m_numbers(numbers) {}

        rows_holder         m_sections;
        filter_bank_numbers m_numbers;
    };


    /// The ramping form's design: the static form's design and the frames a stage takes to reach it,
    /// as `ramped_crossover_design` holds a `crossover_design`. Its length is always written, and 0 is
    /// a jump: it is made by `from_spec(spec, ramp_frames)`, by `from_spec(spec, table, ramp_frames)`
    /// where the design views its table, by `from_table(table, numbers, ramp_frames)` or as
    /// `{filter, ramp_frames}`. It has constructors, where an aggregate would take `{filter}` and make
    /// the length 0.
    template <typename S, std::size_t Bands, std::size_t Sections = 1>
    struct ramped_filter_bank_design {
        using filter_type  = filter_bank_design<S, Bands, Sections>; ///< the words ramped to
        using table_type   = typename filter_type::table_type;       ///< the owned words
        using section_type = typename filter_type::section_type;     ///< one section's words
        using spec_type    = typename filter_type::spec_type;        ///< what the filter is made from
        using rows_holder  = typename filter_type::rows_holder;      ///< the sections, or a view of the caller's

        static constexpr bool holds_by_value = filter_type::holds_by_value; ///< as the filter does

        filter_type   filter;      ///< where a ramp goes
        std::uint32_t ramp_frames; ///< how long it takes; 0 jumps, and more than 2^24 runs as 2^24

        /// This filter, reached over `frames`.
        constexpr ramped_filter_bank_design(const filter_type& to, std::uint32_t frames) noexcept
        : filter(to)
        , ramp_frames(frames) {}

        /// A filter alone is no design of this form, nor of its stage: this constructor exists to say so.
        template <typename Never = void>
        constexpr ramped_filter_bank_design(const filter_type& to) noexcept
        : ramped_filter_bank_design(to, 0) {
            static_assert(
                sizeof(Never*) == 0,
                "sketch: a filter bank that ramps takes its ramp's length: write {filter, ramp_frames}; 0 jumps");
        }

        /// The design of a spec at this length, held by value. The filter's refusals, and
        /// `out_of_range` for a length above `filter_bank_max_ramp_frames`. Outside the audio path.
        static catenae::expected<ramped_filter_bank_design, catenae::status> from_spec(const spec_type& spec,
                                                                                       std::uint32_t frames) noexcept {
            if constexpr (holds_by_value) {
                if (frames > filter_bank_max_ramp_frames) {
                    return catenae::unexpected(catenae::status::out_of_range);
                }
                return reached(filter_type::from_spec(spec), frames);
            }
            else {
                static_assert(holds_by_value, "sketch: a ramping filter bank's design this large is a view of a table "
                                              "its caller keeps: from_spec(spec, table, ramp_frames)");
                return catenae::unexpected(catenae::status::unsupported);
            }
        }

        /// The length is written: this overload exists to say so.
        template <typename Never = void>
        static catenae::expected<ramped_filter_bank_design, catenae::status> from_spec(const spec_type&) noexcept {
            static_assert(
                sizeof(Never*) == 0,
                "sketch: a filter bank that ramps takes its ramp's length: write from_spec(spec, ramp_frames), or "
                "from_spec(spec, table, ramp_frames) where its design views a table; 0 jumps");
            return catenae::unexpected(catenae::status::unsupported);
        }

        /// A larger design at this length, its sections written into `table`, which it views and its
        /// caller keeps. A refusal, the length's too, leaves `table` as it was. Outside the audio path.
        static catenae::expected<ramped_filter_bank_design, catenae::status>
        from_spec(const spec_type& spec, catenae::span<section_type, Bands * Sections> table,
                  std::uint32_t frames) noexcept {
            if constexpr (!holds_by_value) {
                if (frames > filter_bank_max_ramp_frames) {
                    return catenae::unexpected(catenae::status::out_of_range);
                }
                return reached(filter_type::from_spec(spec, table), frames);
            }
            else {
                static_assert(!holds_by_value, "sketch: a ramping filter bank's design this small is held by value: "
                                               "from_spec(spec, ramp_frames)");
                return catenae::unexpected(catenae::status::unsupported);
            }
        }

        /// The length is written: this overload exists to say so.
        template <typename Never = void>
        static catenae::expected<ramped_filter_bank_design, catenae::status>
        from_spec(const spec_type&, catenae::span<section_type, Bands * Sections>) noexcept {
            static_assert(sizeof(Never*) == 0,
                          "sketch: a filter bank that ramps takes its ramp's length: write from_spec(spec, table, "
                          "ramp_frames); 0 jumps");
            return catenae::unexpected(catenae::status::unsupported);
        }

        /// The design of a table at this length: the filter's `from_table()`, and a length above
        /// `filter_bank_max_ramp_frames` refused as its words are (`check::table_rejected`).
        static constexpr ramped_filter_bank_design
        from_table(const rows_holder& table, const filter_bank_numbers& numbers, std::uint32_t frames) noexcept {
            catenae::check_always(frames <= filter_bank_max_ramp_frames, catenae::check::table_rejected);
            return ramped_filter_bank_design{filter_type::from_table(table, numbers), frames};
        }

        /// The length is written: this overload exists to say so.
        template <typename Never = void>
        static constexpr ramped_filter_bank_design from_table(const rows_holder&         table,
                                                              const filter_bank_numbers& numbers) noexcept {
            static_assert(sizeof(Never*) == 0, "sketch: a filter bank that ramps takes its ramp's length: write "
                                               "from_table(table, numbers, ramp_frames); 0 jumps");
            return from_table(table, numbers, 0);
        }

        /// A copy with this filter, reached over the length this one was given.
        constexpr ramped_filter_bank_design with_filter(const filter_type& value) const noexcept {
            return ramped_filter_bank_design{value, ramp_frames};
        }

        /// A copy with this length.
        constexpr ramped_filter_bank_design with_ramp_frames(std::uint32_t value) const noexcept {
            return ramped_filter_bank_design{filter, value};
        }

      private:
        /// A filter's maker's answer as this design's.
        static catenae::expected<ramped_filter_bank_design, catenae::status>
        reached(const catenae::expected<filter_type, catenae::status>& made, std::uint32_t frames) noexcept {
            if (!made) {
                return catenae::unexpected(made.error());
            }
            return ramped_filter_bank_design{*made, frames};
        }
    };


    namespace detail {

        /// One frame of one band: the input through the band's sections, each read at its band node
        /// and scaled by its mix, the sections' memory moved on. Always inlined, as `band_word_at` is: at
        /// `-Os` a compiler leaves either out of line where two loops call it, as the ramping form's two
        /// do (bank/README.md, "At MinSizeRel").
        template <typename T, std::size_t Sections>
        constexpr CATENAE_ALWAYS_INLINE T band_frame(const std::array<band_section<T>, Sections>& words,
                                                     std::array<pair<T>, Sections>& ic, T x) noexcept {
            for (std::size_t s = 0; s < Sections; ++s) {
                const band_section<T>& w = words[s];
                x                        = w.m1 * two_pole_tick(w.g, w.k, pair<T>{w.a1, w.a2}, ic[s], x).band;
            }
            return x;
        }

        /// The sections' memory of a bank: two values a section, a channel and a band.
        template <typename T, std::size_t Ch, std::size_t Bands, std::size_t Sections>
        using bank_memory = std::array<std::array<std::array<pair<T>, Sections>, Ch>, Bands>;

        /// Every frame at rest through every band of `rows`, a band and a channel at a time: the band's
        /// words and the channel's memory are locals over the frames, which a store through `to` cannot
        /// reach. Out of line, a function of each form (`Redesign` is in its name and nowhere in it); a
        /// compiler may copy it.
        template <redesign Redesign, typename T, std::size_t Ch, std::size_t Bands, std::size_t Sections>
        CATENAE_NOINLINE void bank_rest(const band_section<T>* rows, bank_memory<T, Ch, Bands, Sections>& memory,
                                        const T* from, T* to, std::size_t frames) noexcept {
            for (std::size_t b = 0; b < Bands; ++b) {
                std::array<band_section<T>, Sections> words{};
                for (std::size_t s = 0; s < Sections; ++s) {
                    words[s] = rows[b * Sections + s];
                }
                for (std::size_t c = 0; c < Ch; ++c) {
                    std::array<pair<T>, Sections> ic = memory[b][c];
                    for (std::size_t f = 0; f < frames; ++f) {
                        to[f * (Bands * Ch) + b * Ch + c] = band_frame(words, ic, from[f * Ch + c]);
                    }
                    memory[b][c] = ic;
                }
            }
        }

        /// The three words of a section that ramp, where they are going, what a frame adds to each and
        /// the lower end of `g`'s and `k`'s.
        template <typename T>
        struct band_ramp {
            std::array<T, 3> goal;  ///< `g`, `k` and `m1`, the words of the design last seen
            std::array<T, 3> step;  ///< what a frame adds to each
            std::array<T, 2> floor; ///< what `g` and `k` are not below
        };

        /// The words of a section that a new design is noticed by, and that ramp.
        template <typename T>
        constexpr std::array<T, 3> band_moving(const band_section<T>& s) noexcept {
            return {s.g, s.k, s.m1};
        }

        /// Whether two sections' moving words are the same bits. An integer copy of each and a compare,
        /// so a -0 is not a 0, and no call of the C library's compare.
        template <typename T>
        bool band_same_words(const std::array<T, 3>& a, const std::array<T, 3>& b) noexcept {
            using bits_type =
                typename std::conditional<sizeof(T) == sizeof(std::uint32_t), std::uint32_t, std::uint64_t>::type;
            static_assert(sizeof(T) == sizeof(bits_type), "sketch: a word is 32 or 64 bits");
            bits_type differing = 0;
            for (std::size_t i = 0; i < 3; ++i) {
                bits_type x{};
                bits_type y{};
                std::memcpy(&x, &a[i], sizeof(T));
                std::memcpy(&y, &b[i], sizeof(T));
                differing |= static_cast<bits_type>(x ^ y);
            }
            return differing == 0;
        }

        /// A section's moving words with `left` frames of ramp left: each the goal less the step times
        /// the frames left, `g` and `k` not below their lower ends; the goal itself with none left.
        template <typename T>
        CATENAE_ALWAYS_INLINE std::array<T, 3> band_word_at(const band_ramp<T>& r, std::uint32_t left) noexcept {
            if (left == 0) {
                return r.goal;
            }
            const auto       frames = static_cast<T>(left);
            std::array<T, 3> word   = {r.goal[0] - r.step[0] * frames, r.goal[1] - r.step[1] * frames,
                                       r.goal[2] - r.step[2] * frames};
            word[0]                 = word[0] < r.floor[0] ? r.floor[0] : word[0];
            word[1]                 = word[1] < r.floor[1] ? r.floor[1] : word[1];
            return word;
        }

        /// What the bank's two forms share: the ports and what they publish of themselves.
        template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, redesign Redesign>
        class filter_bank_base : public catenae::one_to_one {
            static_assert(Ch >= 1, "sketch: a filter bank has at least one channel");
            static_assert(Bands >= 1, "sketch: a filter bank has a band or more");

          public:
            using input_port  = catenae::port<S, Ch>;         ///< what it reads
            using output_port = catenae::port<S, Bands * Ch>; ///< band b's channel c at b * Ch + c
            using workspace   = catenae::no_workspace;        ///< nothing

            static constexpr std::size_t bands             = Bands;    ///< how many bands
            static constexpr std::size_t sections          = Sections; ///< sections a band
            static constexpr redesign    redesigns         = Redesign; ///< what a new design does
            static constexpr bool        is_in_place       = false;    ///< its output is wider than its input
            static constexpr bool        has_exact_latency = false; ///< a recursion delays each frequency its own way
        };

    } // namespace detail


    /// A band-pass at each of `Bands` bands of a `port<S, Ch>`, the bands side by side on a
    /// `port<S, Bands * Ch>`. `Redesign` chooses its form, and the two forms are its two
    /// specialisations.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections = 1,
              redesign Redesign = redesign::steps>
    class filter_bank;


    /// The static form: its state is the sections' memory, it rests at zero, and a design set between
    /// calls runs from the next frame over the memory the old one left.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections>
    class filter_bank<S, Ch, Bands, Sections, redesign::steps>
    : public detail::filter_bank_base<S, Ch, Bands, Sections, redesign::steps> {
      public:
        using design_type = filter_bank_design<S, Bands, Sections>; ///< what it runs
        using spec_type   = typename design_type::spec_type;        ///< what a design is made from
        using workspace   = catenae::no_workspace;                  ///< nothing

        static constexpr bool rests_at_zero = true; ///< all zero is at rest

        /// The sections' memory and nothing else.
        struct state {
            detail::bank_memory<S, Ch, Bands, Sections> ic; ///< ic1eq and ic2eq
        };

        /// A bank running `design`.
        explicit constexpr filter_bank(const design_type& design) noexcept
        : m_design(design) {}

        /// The static form takes no ramp: this constructor exists to say so.
        template <typename Other, typename = decltype(std::declval<const Other&>().ramp_frames)>
        explicit constexpr filter_bank(const Other& other) noexcept
        : m_design(other.filter) {
            static_assert(sizeof(Other) == 0,
                          "sketch: the static form takes no ramp: a filter bank that ramps is redesign::ramps");
        }

        /// The bank of the design `spec` asks for, held by value, or the designer's status. Outside
        /// the audio path.
        static catenae::expected<filter_bank, catenae::status> from_spec(const spec_type& spec) noexcept {
            return catenae::made<filter_bank>(design_type::from_spec(spec));
        }

        /// The bank of a larger design, its sections written into `table`, which the bank views and
        /// its caller keeps. Outside the audio path.
        static catenae::expected<filter_bank, catenae::status>
        from_spec(const spec_type& spec, catenae::span<band_section<S>, Bands * Sections> table) noexcept {
            return catenae::made<filter_bank>(design_type::from_spec(spec, table));
        }

        /// The static form takes no ramp: this overload exists to say so.
        template <typename Frames, typename = std::enable_if_t<std::is_arithmetic<Frames>::value>>
        static catenae::expected<filter_bank, catenae::status> from_spec(const spec_type&, Frames) noexcept {
            static_assert(sizeof(Frames) == 0,
                          "sketch: the static form takes no ramp: a filter bank that ramps is redesign::ramps");
            return catenae::unexpected(catenae::status::unsupported);
        }

        /// The static form takes no ramp: this overload exists to say so.
        template <typename Frames>
        static catenae::expected<filter_bank, catenae::status>
        from_spec(const spec_type&, catenae::span<band_section<S>, Bands * Sections>, Frames) noexcept {
            static_assert(sizeof(Frames) == 0,
                          "sketch: the static form takes no ramp: a filter bank that ramps is redesign::ramps");
            return catenae::unexpected(catenae::status::unsupported);
        }

        /// The design it runs.
        constexpr const design_type& design() const noexcept {
            return m_design;
        }

        /// A new design, run from the next frame over the memory the old one left: a step. Between
        /// calls only; it cannot fail.
        constexpr void set_design(const design_type& design) noexcept {
            m_design = design;
        }

        /// The static form takes no ramp: this overload exists to say so.
        template <typename Other, typename = decltype(std::declval<const Other&>().ramp_frames)>
        constexpr void set_design(const Other& other) noexcept {
            static_assert(sizeof(Other) == 0,
                          "sketch: the static form takes no ramp: a filter bank that ramps is redesign::ramps");
            m_design = other.filter;
        }

        /// Every frame through every band.
        std::size_t run(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            if constexpr (catenae::detail::k_audit_level) {
                catenae::check_audit(out.size() >= frames * (Bands * Ch), catenae::check::index_out_of_range);
                catenae::check_audit(catenae::flush_to_zero_as_stated<S>(), catenae::check::flush_to_zero);
            }
            detail::bank_rest<redesign::steps, S, Ch, Bands, Sections>(m_design.data(), st.ic, in.data(), out.data(),
                                                                       frames);
            return frames;
        }

        /// The design's `{nominal, deviation}`.
        catenae::stage_latency latency() const noexcept {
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


    /// The ramping form: at rest the static form, bit for bit with contraction off, and a design whose
    /// `g`, `k` or `m1` words are new is ramped to over its `ramp_frames`.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections>
    class filter_bank<S, Ch, Bands, Sections, redesign::ramps>
    : public detail::filter_bank_base<S, Ch, Bands, Sections, redesign::ramps> {
      public:
        using design_type = ramped_filter_bank_design<S, Bands, Sections>; ///< the filter and the ramp's length
        using filter_type = filter_bank_design<S, Bands, Sections>;        ///< the static form's design
        using spec_type   = typename design_type::spec_type;               ///< what a design is made from
        using workspace   = catenae::no_workspace;                         ///< nothing

        static_assert(sizeof(design_type) <= catenae::max_configuration_bytes,
                      "sketch: a filter bank's design is at most 512 bytes");

        /// Where the words are going, how far they have to go, and the sections' memory. The words are
        /// the state's own copy: a design that views a table does not keep them from its caller.
        struct state {
            std::array<detail::band_ramp<S>, Bands * Sections> ramp;      ///< each section's moving words
            std::uint32_t                                      remaining; ///< frames of ramp left
            detail::bank_memory<S, Ch, Bands, Sections>        ic;        ///< ic1eq and ic2eq
        };

        /// A bank of a design. A filter alone is none, and is refused by the design's own words.
        explicit constexpr filter_bank(const design_type& design) noexcept
        : m_design(design) {}

        /// A bank running `filter`, which ramps over `ramp_frames` when it is changed.
        constexpr filter_bank(const filter_type& filter, std::uint32_t ramp_frames) noexcept
        : m_design(filter, ramp_frames) {}

        /// The bank of a spec that ramps over `ramp_frames`, its design held by value, or the
        /// designer's status. Outside the audio path.
        static catenae::expected<filter_bank, catenae::status> from_spec(const spec_type& spec,
                                                                         std::uint32_t    ramp_frames) noexcept {
            return catenae::made<filter_bank>(design_type::from_spec(spec, ramp_frames));
        }

        /// The length is written: this overload exists to say so.
        template <typename Never = void>
        static catenae::expected<filter_bank, catenae::status> from_spec(const spec_type&) noexcept {
            static_assert(
                sizeof(Never*) == 0,
                "sketch: a filter bank that ramps takes its ramp's length: write from_spec(spec, ramp_frames), or "
                "from_spec(spec, table, ramp_frames) where its design views a table; 0 jumps");
            return catenae::unexpected(catenae::status::unsupported);
        }

        /// The bank of a larger design, its sections written into `table`, which the bank views and
        /// its caller keeps. Outside the audio path.
        static catenae::expected<filter_bank, catenae::status>
        from_spec(const spec_type& spec, catenae::span<band_section<S>, Bands * Sections> table,
                  std::uint32_t ramp_frames) noexcept {
            return catenae::made<filter_bank>(design_type::from_spec(spec, table, ramp_frames));
        }

        /// The length is written: this overload exists to say so.
        template <typename Never = void>
        static catenae::expected<filter_bank, catenae::status>
        from_spec(const spec_type&, catenae::span<band_section<S>, Bands * Sections>) noexcept {
            static_assert(sizeof(Never*) == 0,
                          "sketch: a filter bank that ramps takes its ramp's length: write from_spec(spec, table, "
                          "ramp_frames); 0 jumps");
            return catenae::unexpected(catenae::status::unsupported);
        }

        /// The design it runs or is ramping to.
        constexpr const design_type& design() const noexcept {
            return m_design;
        }

        /// A new design, ramped to from the next call of a frame or more. Between calls only. A filter
        /// alone is refused by the design's own words.
        constexpr void set_design(const design_type& design) noexcept {
            m_design = design;
        }

        /// At the design, with no ramp running and empty memory.
        void reset(state& st) const noexcept {
            settle(st);
            st.ic = {};
        }

        /// Every frame through every band, ramping where the design's words are new.
        std::size_t run(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            if constexpr (catenae::detail::k_audit_level) {
                catenae::check_audit(out.size() >= frames * (Bands * Ch), catenae::check::index_out_of_range);
                catenae::check_audit(catenae::flush_to_zero_as_stated<S>(), catenae::check::flush_to_zero);
            }
            if (frames == 0) {
                return 0;
            }
            // A ramp starts here and nowhere else, so the words it starts from are ones a frame ran:
            // a design set and replaced before any frame ran is never ramped from, but for the one the
            // state was reset at, whose words the reset took.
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
                // A ramp's last frame runs the design's own words, so it is a frame at rest, by this
                // form's function for one.
                st.remaining = 0;
                detail::bank_rest<redesign::ramps, S, Ch, Bands, Sections>(
                    m_design.filter.data(), st.ic, in.data() + moving * Ch, out.data() + moving * (Bands * Ch),
                    frames - moving);
            }
            return frames;
        }

        /// The design's `{nominal, deviation}`. A ramp that is running is not in it.
        catenae::stage_latency latency() const noexcept {
            return m_design.filter.latency();
        }

        /// The design's exact tail. A ramp that is running is not in it.
        std::size_t tail_frames() const noexcept {
            return m_design.filter.tail_frames();
        }

        /// The design's practical tail. A ramp that is running is not in it.
        std::size_t practical_tail_frames() const noexcept {
            return m_design.filter.practical_tail_frames();
        }

        /// The design's residue bound.
        float flush_residue() const noexcept {
            return m_design.filter.flush_residue();
        }

      private:
        /// Whether the design's moving words are other than the ones the state is going to, read
        /// through the design's view where it holds one. At rest every section is read, so this is
        /// what a call costs over the static form's.
        bool is_new(const state& st) const noexcept {
            const band_section<S>* const rows = m_design.filter.data();
            for (std::size_t i = 0; i < Bands * Sections; ++i) {
                if (!detail::band_same_words(st.ramp[i].goal, detail::band_moving(rows[i]))) {
                    return true;
                }
            }
            return false;
        }

        /// The state at the design's words with no ramp running, its memory left alone.
        void settle(state& st) const noexcept {
            const band_section<S>* const rows = m_design.filter.data();
            for (std::size_t i = 0; i < Bands * Sections; ++i) {
                const std::array<S, 3> goal = detail::band_moving(rows[i]);
                st.ramp[i]                  = {goal, {}, {goal[0], goal[1]}};
            }
            st.remaining = 0;
        }

        /// A ramp from the words the last frame ran to the design's, or a jump: at a length of 0, and
        /// where a word the state holds is not finite, from which a ramp would not be either.
        void start(state& st) const noexcept {
            const std::uint32_t length =
                m_design.ramp_frames > filter_bank_max_ramp_frames ? filter_bank_max_ramp_frames : m_design.ramp_frames;
            bool jump = length == 0;
            for (std::size_t i = 0; i < Bands * Sections && !jump; ++i) {
                for (const S word : detail::band_word_at(st.ramp[i], st.remaining)) {
                    jump = jump || !catenae::detail::svf_finite(word);
                }
            }
            if (jump) {
                settle(st);
                return;
            }
            const band_section<S>* const rows = m_design.filter.data();
            for (std::size_t i = 0; i < Bands * Sections; ++i) {
                detail::band_ramp<S>&  r   = st.ramp[i];
                const std::array<S, 3> now = detail::band_word_at(r, st.remaining);
                r.goal                     = detail::band_moving(rows[i]);
                for (std::size_t w = 0; w < 3; ++w) {
                    r.step[w] = (r.goal[w] - now[w]) / static_cast<S>(length);
                }
                for (std::size_t w = 0; w < 2; ++w) {
                    r.floor[w] = now[w] < r.goal[w] ? now[w] : r.goal[w];
                }
            }
            st.remaining = length;
        }

        /// `frames` frames of a running ramp, fewer than it has left, a band at a time: each frame's
        /// words from the goal and the frames left, `a1` and `a2` derived from them, and every channel
        /// through the band's sections.
        static void ramp(state& st, const S* from, S* to, std::size_t frames) noexcept {
            for (std::size_t b = 0; b < Bands; ++b) {
                std::array<detail::band_ramp<S>, Sections> r{};
                for (std::size_t s = 0; s < Sections; ++s) {
                    r[s] = st.ramp[b * Sections + s];
                }
                std::array<std::array<pair<S>, Sections>, Ch> ic   = st.ic[b];
                std::uint32_t                                 left = st.remaining;
                for (std::size_t f = 0; f < frames; ++f) {
                    --left;
                    std::array<band_section<S>, Sections> words{};
                    for (std::size_t s = 0; s < Sections; ++s) {
                        const std::array<S, 3> w       = detail::band_word_at(r[s], left);
                        const pair<S>          derived = two_pole_derived(w[0], w[1]);
                        words[s]                       = {w[0], w[1], w[2], derived[0], derived[1]};
                    }
                    for (std::size_t c = 0; c < Ch; ++c) {
                        to[f * (Bands * Ch) + b * Ch + c] = detail::band_frame(words, ic[c], from[f * Ch + c]);
                    }
                }
                st.ic[b] = ic;
            }
        }

        design_type m_design;
    };


} // namespace sketch


namespace catenae {

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, sketch::redesign Redesign>
    struct is_stage<sketch::filter_bank<S, Ch, Bands, Sections, Redesign>> : std::true_type {};

    /// A design that views its caller's table says so, and so does the bank that holds it.
    template <typename S, std::size_t Bands, std::size_t Sections>
    struct holds_view<sketch::filter_bank_design<S, Bands, Sections>>
    : std::bool_constant<!sketch::filter_bank_design<S, Bands, Sections>::holds_by_value> {};

    template <typename S, std::size_t Bands, std::size_t Sections>
    struct holds_view<sketch::ramped_filter_bank_design<S, Bands, Sections>>
    : holds_view<sketch::filter_bank_design<S, Bands, Sections>> {};

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, sketch::redesign Redesign>
    struct holds_view<sketch::filter_bank<S, Ch, Bands, Sections, Redesign>>
    : holds_view<sketch::filter_bank_design<S, Bands, Sections>> {};

} // namespace catenae

#endif // SKETCH_FILTER_BANK_H
