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
/// whose geometric mean is the centre and whose difference is the centre over Q, which for a list a
/// maker gave are the list's own edges, and each edge is taken through the tangent, so the edges
/// fall where they are asked at any rate and the peak a little off the centre near Nyquist.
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
/// `Redesign` is the seam's argument, the one enum the crossover takes. `redesign::steps` is the
/// only form written, and the default here by the sketch's own choice (the design's answers give a
/// default to the crossover alone): the state is the sections' memory and nothing else and rests at
/// zero, a call compares nothing, and `set_design()` is an assignment, the next frame running the
/// new words over the memory the old ones left. `redesign::ramps` does not compile: a bank that
/// ramps is not yet written.
///
/// | Contract   |                                                                                          |
/// |------------|------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in; `port<S, Bands * Ch>` out, band b's channel c at `b * Ch + c`          |
/// | Ratio      | 1:1, not in place, input group 1                                                         |
/// | Configured | a `filter_bank_design<S, Bands, Sections>`, by value to 512 bytes and by view beyond     |
/// | Made by    | `from_spec(spec)`, `from_spec(spec, table)` where it views, or `from_table()`, checked   |
/// | Table      | a refused `from_spec(spec, table)` leaves `table` as it was; one that is made writes it, |
/// |            | so no bank that views `table` runs during the call                                       |
/// | Refused    | `invalid_argument`: a number not finite or not above 0; `out_of_range`: an edge or a     |
/// |            | section's corner outside the format's frequencies, a `k` outside 1/100 to 16             |
/// | State      | two values a section, a channel and a band; at rest all zero (`rests_at_zero`)           |
/// | Workspace  | none                                                                                     |
/// | Latency    | not exact: the middle of the bands' group delays across each band's own pass band (its   |
/// |            | centre, its edges and 63 frequencies between them), and half their spread                |
/// | Tail       | the slowest band's: each band's the sum of its sections', as `svf_design` gives them     |
/// | Formats    | float and double                                                                         |
/// | Limits     | a design stepped under a signal clicks; bands near Nyquist; the lowest band's tail       |
///
/// Of `catenae::detail` it names `svf_damped`, `svf_finite`, `k_audit_level` and
/// `flush_to_zero_as_stated`, with the seam's names.

#ifndef SKETCH_FILTER_BANK_H
#define SKETCH_FILTER_BANK_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/check.h"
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
        /// The band's two -3 dB edges are where the list puts them: the two frequencies whose
        /// geometric mean is the centre and whose difference is the centre over Q, each taken through
        /// the tangent. An RTA's fractional-octave band.
        edges,
        /// The band's peak is on the centre and its Q is the prototype's: `g0 = tan(pi fc)`,
        /// `d = 1 / Q`. At one section the cookbook's band-pass of 0 dB peak; a vocoder's band.
        centre,
    };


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


    namespace detail {

        /// One frame of one band: the input through the band's sections, each read at its band node
        /// and scaled by its mix, the sections' memory moved on.
        template <typename T, std::size_t Sections>
        constexpr T band_frame(const std::array<band_section<T>, Sections>& words, std::array<pair<T>, Sections>& ic,
                               T x) noexcept {
            for (std::size_t s = 0; s < Sections; ++s) {
                const band_section<T>& w = words[s];
                x                        = w.m1 * two_pole_tick(w.g, w.k, pair<T>{w.a1, w.a2}, ic[s], x).band;
            }
            return x;
        }

    } // namespace detail


    /// A band-pass at each of `Bands` bands of a `port<S, Ch>`, the bands side by side on a
    /// `port<S, Bands * Ch>`.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections = 1,
              redesign Redesign = redesign::steps>
    class filter_bank : public catenae::one_to_one {
        static_assert(Redesign == redesign::steps,
                      "sketch: a filter bank that ramps to a new design is not yet written: "
                      "filter_bank<S, Ch, Bands, Sections> is the static form, whose set_design() steps");
        static_assert(Ch >= 1, "sketch: a filter bank has at least one channel");
        static_assert(Bands >= 1, "sketch: a filter bank has a band or more");

      public:
        using input_port  = catenae::port<S, Ch>;                   ///< what it reads
        using output_port = catenae::port<S, Bands * Ch>;           ///< band b's channel c at b * Ch + c
        using design_type = filter_bank_design<S, Bands, Sections>; ///< what it runs
        using spec_type   = typename design_type::spec_type;        ///< what a design is made from
        using workspace   = catenae::no_workspace;                  ///< nothing

        static constexpr std::size_t bands             = Bands;    ///< how many bands
        static constexpr std::size_t sections          = Sections; ///< sections a band
        static constexpr redesign    redesigns         = Redesign; ///< what a new design does
        static constexpr bool        is_in_place       = false;    ///< its output is wider than its input
        static constexpr bool        has_exact_latency = false;    ///< a recursion delays each frequency its own way
        static constexpr bool        rests_at_zero     = true;     ///< all zero is at rest

        /// The sections' memory and nothing else: two values a section, a channel and a band.
        struct state {
            std::array<std::array<std::array<pair<S>, Sections>, Ch>, Bands> ic; ///< ic1eq and ic2eq
        };

        /// A bank running `design`.
        explicit constexpr filter_bank(const design_type& design) noexcept
        : m_design(design) {}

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

        /// The design it runs.
        constexpr const design_type& design() const noexcept {
            return m_design;
        }

        /// A new design, run from the next frame over the memory the old one left: a step. Between
        /// calls only; it cannot fail.
        constexpr void set_design(const design_type& design) noexcept {
            m_design = design;
        }

        /// Every frame through every band, a band and a channel at a time: the band's words and the
        /// channel's memory are locals over the frames, which a store through `out` cannot reach.
        std::size_t run(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            if constexpr (catenae::detail::k_audit_level) {
                catenae::check_audit(out.size() >= frames * (Bands * Ch), catenae::check::index_out_of_range);
                catenae::check_audit(catenae::detail::flush_to_zero_as_stated<S>(), catenae::check::flush_to_zero);
            }
            const S* const               from = in.data();
            S* const                     to   = out.data();
            const band_section<S>* const rows = m_design.data();
            for (std::size_t b = 0; b < Bands; ++b) {
                std::array<band_section<S>, Sections> words{};
                for (std::size_t s = 0; s < Sections; ++s) {
                    words[s] = rows[b * Sections + s];
                }
                for (std::size_t c = 0; c < Ch; ++c) {
                    std::array<pair<S>, Sections> ic = st.ic[b][c];
                    for (std::size_t f = 0; f < frames; ++f) {
                        to[f * (Bands * Ch) + b * Ch + c] = detail::band_frame(words, ic, from[f * Ch + c]);
                    }
                    st.ic[b][c] = ic;
                }
            }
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


} // namespace sketch


namespace catenae {

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, sketch::redesign Redesign>
    struct is_stage<sketch::filter_bank<S, Ch, Bands, Sections, Redesign>> : std::true_type {};

    /// A design that views its caller's table says so, and so does the bank that holds it.
    template <typename S, std::size_t Bands, std::size_t Sections>
    struct holds_view<sketch::filter_bank_design<S, Bands, Sections>>
    : std::bool_constant<!sketch::filter_bank_design<S, Bands, Sections>::holds_by_value> {};

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, sketch::redesign Redesign>
    struct holds_view<sketch::filter_bank<S, Ch, Bands, Sections, Redesign>>
    : holds_view<sketch::filter_bank_design<S, Bands, Sections>> {};

} // namespace catenae

#endif // SKETCH_FILTER_BANK_H
