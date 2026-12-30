/// @file band_meter.h
/// @brief `band_meter`: the level in each band of a filter bank, a real-time analyzer's meter.
///
/// It is an analyzer: `tap<Ch, band_meter<S, Ch, Bands, ...>>` stands in a chain and passes its input
/// untouched. It holds a static filter bank's design and its memory, runs the bank's own band-passes
/// over each frame and keeps, for each band and channel, a mean square under an exponential time
/// weighting, `m += (y^2 - m) a` every frame, y the band's output and `a = 1 - exp(-1 / T)`, T the time
/// constant in frames. Every `Hop` frames it takes its result: a level a band and a channel, or, with
/// `meter_channels::summed`, a band's levels added over the channels. `decibels()` reads one, off the
/// audio path: 0 dB for a mean square of 1, so a sine of amplitude 1 reads -3.01 dB.
///
/// The time constant is the design's, in frames, so a change of weighting is a design set between
/// calls and a rate known at run time needs no new type. `time_weighting_fast()` and
/// `time_weighting_slow()` are the 0.125 s and 1 s a sound level meter names F and S. The design holds
/// `a`: `coefficient_of()` makes one from a T, and `from_table()` takes it with the bank's design as it
/// stands, so F and S share a bank that is designed once. No class of a standard is claimed, for a band
/// or for a weighting.
///
/// A level below the smallest normal value reads 0. That is asked at a result and nowhere else, so
/// with whole hops counted from the reset no result of a falling level depends on how its frames were
/// split into calls. A new design steps, as the static bank's does: the bands run their new words over
/// the memory the old ones left, and the levels go on from where they stand.
///
/// A band of low order passes noise from outside its edges and reads it high, by its noise bandwidth,
/// so an analyzer that is to read levels between edges takes three sections. It assumes what the bank
/// does: that a table its design views outlives it and is written between its calls alone, and that
/// the host's flush-to-zero setting is the one the build states, which the audit level checks.
///
/// | Contract   |                                                                                                   |
/// |------------|---------------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in, none out                                                                        |
/// | Configured | a `band_meter_design<S, Bands, Sections>`, the bank's design and `a`; `set_design()` between      |
/// |            | calls; it views the bank's table where the bank's design does, and so does a `tap` of the meter   |
/// | Made by    | `from_spec(spec)`, `from_spec(spec, table)` where it views, or a design's `from_table(bank, a)`   |
/// | Results    | every `Hop` frames, the levels at the hop's last frame                                            |
/// | Result     | `std::array<S, Bands * lanes>`, mean squares, band b's lane c at `b * lanes + c`; `lanes` is Ch   |
/// |            | for `each` and 1 for `summed`                                                                     |
/// | Reading    | `decibels(mean_square)`: 10 log10 of it, off the audio path                                       |
/// | State      | two values a section a channel, a level a band a channel, the latest result and two counts; at    |
/// |            | rest all zero (`rests_at_zero`)                                                                   |
/// | Rejects    | `invalid_argument`: a T not finite or not above 0; `out_of_range`: a T under a frame or above     |
/// |            | 2^20 frames in float, 2^49 in double; then the bank's, each before a table is written             |
/// | Checks     | `from_table()`: `check::table_rejected` for an `a` that no such T has, four epsilons of the       |
/// |            | format allowed past either end                                                                    |
/// | Formats    | float and double                                                                                  |
/// | Limits     | the bands' delay, a long time constant's dead band, noise through a low order, a held band, not   |
/// |            | finite                                                                                            |
///
/// Its requirements, @reqref{CAT-BAND-METER-001} to @reqref{CAT-BAND-METER-018}, are in
/// `requirements/band_meter.sdoc`, its limits @reqref{CAT-BAND-METER-014} to
/// @reqref{CAT-BAND-METER-018}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_BAND_METER_H
#define CATENAE_BAND_METER_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/analyzer_traits.h"
#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/detail/filter_bank_kernel.h"
#include "catenae/detail/meter.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/expected.h"
#include "catenae/filter_bank_design.h"
#include "catenae/made.h"
#include "catenae/namespace.h"
#include "catenae/port.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/table_view.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// What a band meter's result holds of its channels.
enum class meter_channels : std::uint8_t {
    each,   ///< a level a band and a channel
    summed, ///< a band's levels added over the channels
};


/// The time constant F, 0.125 s, in frames at `rate` hertz.
template <typename S, typename Rate>
constexpr S time_weighting_fast(Rate rate) noexcept {
    static_assert(std::is_floating_point<S>::value, "catenae: a time constant is a float's or a double's frames");
    return static_cast<S>(rate) * static_cast<S>(0.125);
}


/// The time constant S, 1 s, in frames at `rate` hertz.
template <typename S, typename Rate>
constexpr S time_weighting_slow(Rate rate) noexcept {
    static_assert(std::is_floating_point<S>::value, "catenae: a time constant is a float's or a double's frames");
    return static_cast<S>(rate);
}


namespace detail {

    /// The format a band meter's bank is in: a stand-in for one `band_meter_checks` refuses, so that
    /// refusal prints alone. Apart from the refusals, since Clang finds no member of a class that has one.
    template <typename S>
    using band_meter_real_t = std::conditional_t<std::is_same<S, double>::value, double, float>;

    /// What no band meter compiles without; its bank refuses its counts of bands and sections.
    template <typename S>
    struct band_meter_checks {
        static_assert(is_sample_format<S>::value, "catenae: a band meter's samples are float or double");
        static_assert(!is_sample_format<S>::value || std::is_same<S, float>::value || std::is_same<S, double>::value,
                      "catenae: a band meter is float's or double's: in a fixed-point chain, convert to float or "
                      "double before its tap and back after it");

        static constexpr bool k_made = true; ///< read where each is asked
    };

    // The compiled coefficient (src/filter_bank_design.cpp): `1 - exp(-1 / frames)`, in the type it is
    // given.
    float  band_meter_coefficient(float frames) noexcept;
    double band_meter_coefficient(double frames) noexcept;

    /// The longest time constant, in frames: 2^(digits - 4), at which a level that rises stops a
    /// sixteenth short.
    template <typename S>
    inline constexpr S k_band_meter_longest =
        static_cast<S>(std::uint64_t{1} << static_cast<unsigned>(std::numeric_limits<S>::digits - 4));

    /// The least coefficient: `c (1 - c)`, c the reciprocal of the longest time constant, whose own is
    /// `c (1 - c / 2)` and a little. The two are four epsilons apart, which leaves a maths library's
    /// rounding room; the coefficient of half a frame more than the longest stands here.
    template <typename S>
    inline constexpr S k_band_meter_least = (S{1} / k_band_meter_longest<S>)*(S{1} - S{1} / k_band_meter_longest<S>);

    /// The largest: one frame's, `1 - 1 / e`, and four epsilons, for the same reason.
    template <typename S>
    inline constexpr S k_band_meter_largest =
        static_cast<S>(0.632120558828557678404476229838539) * (S{1} + S{4} * std::numeric_limits<S>::epsilon());

} // namespace detail


/// What a band meter's designer is asked for: its bank's spec and its time constant in frames.
/// `band_meter_spec<S, Bands>{}` is the default bank's bands read with the time weighting F at 48 kHz.
template <typename S, std::size_t Bands>
struct band_meter_spec {
    static_assert(detail::band_meter_checks<S>::k_made, "catenae: a band meter's spec");

    using real      = detail::band_meter_real_t<S>;  ///< the type its numbers are in
    using bank_spec = filter_bank_spec<real, Bands>; ///< the bank's

    bank_spec bank;                              ///< its bands and how each is read
    real      time_constant_frames = real{6000}; ///< the weighting's T

    /// A copy with this bank.
    constexpr band_meter_spec with_bank(const bank_spec& value) const noexcept {
        return with(*this, &band_meter_spec::bank, value);
    }

    /// A copy with this time constant.
    constexpr band_meter_spec with_time_constant_frames(real value) const noexcept {
        return with(*this, &band_meter_spec::time_constant_frames, value);
    }
};


/// A bank's design and the coefficient its levels are weighted by. A class, not an aggregate: only
/// `from_spec()` and `from_table()` produce one.
template <typename S, std::size_t Bands, std::size_t Sections = 1>
class band_meter_design {
    static_assert(detail::band_meter_checks<S>::k_made, "catenae: a band meter's design");

  public:
    using real         = detail::band_meter_real_t<S>;              ///< what its designer works in
    using bank_type    = filter_bank_design<real, Bands, Sections>; ///< the bank's design
    using section_type = band_section<real>;                        ///< one section's words
    using spec_type    = band_meter_spec<S, Bands>;                 ///< what it is made from

    /// Whether the bank's sections are held, and not viewed.
    static constexpr bool holds_by_value = bank_type::holds_by_value;

    /// The longest time constant it is made with, in frames: 1,048,576 in float and 2^49 in double.
    static constexpr real longest_time_constant_frames = detail::k_band_meter_longest<real>;

    /// The design `spec` asks for, its bank's sections held, or the card's status. Outside the audio
    /// path.
    static expected<band_meter_design, status> from_spec(const spec_type& spec) noexcept {
        const expected<real, status> a = coefficient_of(spec.time_constant_frames);
        if (!a) {
            return unexpected(a.error());
        }
        return over(bank_type::from_spec(spec.bank), a);
    }

    /// A larger design, its bank's sections written into `table`, which it views and its caller keeps,
    /// or the card's status, which leaves `table` as it was. Outside the audio path.
    static expected<band_meter_design, status> from_spec(const spec_type&                     spec,
                                                         span<section_type, Bands * Sections> table) noexcept {
        const expected<real, status> a = coefficient_of(spec.time_constant_frames);
        if (!a) {
            return unexpected(a.error());
        }
        return over(bank_type::from_spec(spec.bank, table), a);
    }

    /// The design of a bank's and a coefficient, checked: one `coefficient_of()` makes, or a table's. One
    /// that fails does not initialise a constant; at run time it reaches the handler.
    static constexpr band_meter_design from_table(const bank_type& bank, real coefficient) noexcept {
        check_always(coefficient >= detail::k_band_meter_least<real>
                         && coefficient <= detail::k_band_meter_largest<real>,
                     check::table_rejected);
        return band_meter_design(bank, coefficient);
    }

    /// The coefficient of a time constant in frames, or the card's status. Outside the audio path.
    static expected<real, status> coefficient_of(real time_constant_frames) noexcept {
        if (!detail::svf_finite(time_constant_frames) || time_constant_frames <= real{0}) {
            return unexpected(status::invalid_argument);
        }
        if (time_constant_frames < real{1} || time_constant_frames > longest_time_constant_frames) {
            return unexpected(status::out_of_range);
        }
        return detail::band_meter_coefficient(time_constant_frames);
    }

    /// The bank's design.
    constexpr const bank_type& bank() const noexcept {
        return m_bank;
    }

    /// What a level moves toward a frame's square by.
    constexpr real coefficient() const noexcept {
        return m_coefficient;
    }

  private:
    /// The design of a bank that was made and a coefficient, or the bank's status.
    static expected<band_meter_design, status> over(const expected<bank_type, status>& bank,
                                                    const expected<real, status>&      a) noexcept {
        if (!bank) {
            return unexpected(bank.error());
        }
        return band_meter_design(*bank, *a);
    }

    constexpr band_meter_design(const bank_type& bank, real coefficient) noexcept
    : m_bank(bank)
    , m_coefficient(coefficient) {}

    bank_type m_bank;
    real      m_coefficient;
};


/// The level in each of `Bands` bands of a `port<S, Ch>`, `Sections` sections each, a result every `Hop`
/// frames; `Channels` is whether a band's channels have a level each or one between them.
template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections = 1, std::size_t Hop = 480,
          meter_channels Channels = meter_channels::each>
class band_meter {
    static_assert(detail::band_meter_checks<S>::k_made, "catenae: a band meter");
    using real = detail::band_meter_real_t<S>;
    static_assert(Ch >= 1, "catenae: a band meter has a channel or more");
    static_assert(Hop >= 1 && Hop <= std::size_t{1} << 31u, "catenae: a meter's hop is 1 to 2^31 frames");

  public:
    using input_port   = port<S, Ch>;                           ///< what it reads
    using design_type  = band_meter_design<S, Bands, Sections>; ///< the bank's design and the coefficient
    using spec_type    = band_meter_spec<S, Bands>;             ///< what its designer is asked for
    using section_type = typename design_type::section_type;    ///< one section's words
    using reading_type = real;                                  ///< what a reading in dB is in

    static constexpr std::size_t    bands         = Bands;    ///< how many
    static constexpr std::size_t    sections      = Sections; ///< a band's
    static constexpr meter_channels channels      = Channels; ///< what a result holds of the channels
    static constexpr std::size_t    lanes         = Channels == meter_channels::each ? Ch : 1; ///< levels a band
    static constexpr std::size_t    hop_frames    = Hop;                                       ///< between results
    static constexpr std::size_t    window_frames = Hop;  ///< the weighting holds the rest
    static constexpr bool           rests_at_zero = true; ///< all zero is at rest

    /// Mean squares, band b's lane c at `b * lanes + c`.
    using result_type = std::array<real, Bands * lanes>;

    /// The bank's memory, the levels, the latest result and the counts.
    struct state {
        detail::filter_bank_memory<real, Ch, Bands, Sections> bank;   ///< two values a section, a channel, a band
        std::array<real, Bands * Ch>                          level;  ///< band b's channel c at `b * Ch + c`
        result_type                                           latest; ///< the levels at the last whole hop
        std::uint32_t                                         frames; ///< frames into the hop
        std::uint32_t                                         ready;  ///< results since reset, wrapping
    };

    /// A meter of `design`.
    explicit constexpr band_meter(const design_type& design) noexcept
    : m_design(design) {}

    /// The meter of the design `design_type::from_spec(spec)` makes, its bank's sections held, or the
    /// designer's status. Outside the audio path.
    static expected<band_meter, status> from_spec(const spec_type& spec) noexcept {
        return made<band_meter>(design_type::from_spec(spec));
    }

    /// The meter of a larger design, its bank's sections written into `table`, which the meter views and
    /// its caller keeps, or the designer's status. Outside the audio path.
    static expected<band_meter, status> from_spec(const spec_type&                     spec,
                                                  span<section_type, Bands * Sections> table) noexcept {
        return made<band_meter>(design_type::from_spec(spec, table));
    }

    /// The design it runs.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, run from the next frame. Between calls only; it cannot fail.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// Every frame through every band and its level; a result at each hop's end.
    void analyze(state& st, span<const real> in) const noexcept {
        if constexpr (detail::k_audit_level) {
            check_audit(detail::flush_to_zero_as_stated<real>(), check::flush_to_zero);
        }
        const std::size_t frames = in.size() / Ch;
        const real* const x      = in.data();
        std::size_t       done   = 0;
        while (done < frames) {
            const std::size_t n = frames - done < Hop - st.frames ? frames - done : Hop - st.frames;
            follow(st, x + done * Ch, n);
            done += n;
            st.frames += static_cast<std::uint32_t>(n);
            if (st.frames == Hop) {
                take(st);
                st.frames = 0;
                ++st.ready;
            }
        }
    }

    /// The latest result.
    const result_type& result(const state& st) const noexcept {
        return st.latest;
    }

    /// Results since reset, a count that wraps.
    std::uint32_t results_ready(const state& st) const noexcept {
        return st.ready;
    }

    /// 10 log10 of a mean square: 0 dB for a mean square of 1, minus infinity for 0. Off the audio path.
    static reading_type decibels(real mean_square) noexcept {
        return detail::power_db(mean_square);
    }

  private:
    /// `frames` frames of `x` through each band, a channel at a time, as the static bank runs them, each
    /// one's square taken into its level: what the bank writes, the meter weighs.
    void follow(state& st, const real* x, std::size_t frames) const noexcept {
        const section_type* const rows = m_design.bank().data();
        const real                a    = m_design.coefficient();
        for (std::size_t b = 0; b < Bands; ++b) {
            std::array<section_type, Sections> words{};
            for (std::size_t s = 0; s < Sections; ++s) {
                words[s] = rows[b * Sections + s];
            }
            for (std::size_t c = 0; c < Ch; ++c) {
                detail::band_memory<real, Sections> ic = st.bank[b][c];
                real                                m  = st.level[b * Ch + c];
                for (std::size_t f = 0; f < frames; ++f) {
                    const real y = detail::band_frame(words, ic, x[f * Ch + c]);
                    m += (y * y - m) * a;
                }
                st.bank[b][c]        = ic;
                st.level[b * Ch + c] = m;
            }
        }
    }

    /// The result from the levels, one below the smallest normal value become 0 first: here, at a whole
    /// hop, and not where a call ends, so a result hangs on the hops alone.
    static void take(state& st) noexcept {
        for (real& level : st.level) {
            level = level < std::numeric_limits<real>::min() ? real{0} : level;
        }
        for (std::size_t b = 0; b < Bands; ++b) {
            for (std::size_t c = 0; c < lanes; ++c) {
                st.latest[b * lanes + c] = st.level[b * Ch + c];
            }
            for (std::size_t c = lanes; c < Ch; ++c) {
                st.latest[b] += st.level[b * Ch + c]; // summed: lanes is 1, and the first is taken above
            }
        }
    }

    design_type m_design;
};


template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, std::size_t Hop, meter_channels Channels>
struct is_analyzer<band_meter<S, Ch, Bands, Sections, Hop, Channels>> : std::true_type {};

/// A meter's design holds a view where its bank's does.
template <typename S, std::size_t Bands, std::size_t Sections>
struct holds_view<band_meter_design<S, Bands, Sections>>
: holds_view<typename band_meter_design<S, Bands, Sections>::bank_type> {};

/// A meter holds a view where its design does.
template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, std::size_t Hop, meter_channels Channels>
struct holds_view<band_meter<S, Ch, Bands, Sections, Hop, Channels>>
: holds_view<band_meter_design<S, Bands, Sections>> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_BAND_METER_H
