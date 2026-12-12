/// @file howl_detector.h
/// @brief `howl_detector`: whether each channel howls, at every hop, by a bank of resonators, each
/// band's growth per loop pass, and a level catch.
///
/// `howl_detector<S, Ch, Bands, Hop, Slots>` reads each channel through `Bands` resonators whose
/// centres are spaced evenly in octaves from the spec's lowest to its highest, each the bilinear
/// band-pass of unit peak gain at Q (Bristow-Johnson's cookbook) behind an attack and release
/// envelope, and decides at every hop of `Hop` frames. A band is prominent where it, or a
/// neighbour, stands above the mean of the other bands by the spec's prominence; its level, the
/// loudest of it and its two neighbours, goes into a ring of the last `slots` hops, and a line
/// fitted through the ring by least squares gives its slope. A prominent band whose slope reaches
/// the spec's growth a loop pass, its fit within the spec's linearity, integrates its slope, taking
/// up a neighbour's rise of the hop before, and the verdict is growth when a rise reaches the
/// spec's; else, with the level catch on, ceiling when the hop's power reaches it, or level when the
/// power stands over a programme level, which follows the power while no band grows, by the spec's
/// level and the peak band's prominence by its own. A verdict holds `hold` seconds. The design is a
/// few numbers: `reset()` computes each resonator from the two edges and Q, the frequency by
/// `octaves_to_frequency`'s quotient and the tangent by the state-variable filter's fit, so no
/// maths library runs at reset or on the audio path, where the levels are decibels by catenae's
/// own log2 and every threshold in decibels is compared as a ratio. The structure, its defaults
/// and its decisions are MuTap's howl_detector.h at c6ce7a7 (NOTICE.md); its thresholds and its
/// readings are the stage's own. It is an analyzer, `tap<Ch, howl_detector<...>>`, and the howl
/// guard's detector, which runs one channel's hops through `run()` and reads its verdict.
///
/// | Contract    |                                                                                          |
/// |-------------|------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in, none out                                                               |
/// | Configured  | a `howl_detector_design<S>`, by `from_spec(spec, rate)` or `from_table()`                |
/// | Spec        | `howl_detector_spec<S>`, MuTap's defaults: 32 bands from 150 Hz to 16 kHz at Q 14, ...;  |
/// |             | `feedback(rate, hop)` its guard preset's, the top band and the fit forced by geometry    |
/// | Rejects     | `invalid_argument`: a rate not finite or not above 0; `out_of_range`: an edge, a time or |
/// |             | a threshold outside its range, a window under 3 hops or past `Slots`, an unstable band   |
/// | Results     | every `Hop` frames, each channel's `howl_reading<S>`: its trigger and hold, its peak and |
/// |             | line bands, prominence, growth, rise, power, level over the programme and confidence     |
/// | State       | per channel each band's coefficients, recursion, envelope and ring, and the decision's   |
/// | Rest        | `reset()`: the coefficients computed, every channel cleared                              |
/// | Formats     | float and double                                                                         |
/// | Arithmetic  | no maths library at reset or on the audio path; the designer calls it, in S              |
/// | Contraction | pinned with it off: the bank and the decision are compiled in the core                   |
/// | Limits      | growth trips a tone growing at 60, 100 and 600 dB/s at hops 673, 403 and 72; float gives |
/// |             | double's verdict on a howl born in a loop                                                |
///
/// Its requirements, @reqref{CAT-HOWL-DETECTOR-001} to @reqref{CAT-HOWL-DETECTOR-012}, are in
/// `requirements/howl_detector.sdoc`, its limits @reqref{CAT-HOWL-DETECTOR-010} and
/// @reqref{CAT-HOWL-DETECTOR-011}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_HOWL_DETECTOR_H
#define CATENAE_HOWL_DETECTOR_H

#include <cmath>

#include "catenae/analyzer_traits.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// Which path fired a howl detector's verdict on its last hop.
enum class howl_trigger : std::uint8_t {
    none,    ///< no verdict
    growth,  ///< a prominent line's integrated growth
    ceiling, ///< the hop's power at the ceiling
    level,   ///< the hop's power over the programme level, gated on prominence
};


/// What a howl detector is designed from, in hertz, seconds and decibels: MuTap's defaults. An
/// aggregate, `howl_detector_spec<float>{}.with_loop_period(0.02f)`.
template <typename S>
struct howl_detector_spec {
    S    f_lo_hz             = S(150);    ///< the lowest band's centre, above 0
    S    f_hi_hz             = S(16000);  ///< the highest's, below the rate's half
    S    q                   = S(14);     ///< each resonator's Q, above 0
    S    attack              = S(0.005);  ///< seconds: a band envelope's attack, above 0
    S    release             = S(0.050);  ///< seconds: its release, above 0
    S    loop_period         = S(0.010);  ///< seconds: one trip round the loop, above 0
    S    growth_window       = S(0.0213); ///< seconds: a line's fit, 3 hops at least
    S    prominence_db       = S(18);     ///< a growing line's prominence
    S    growth_db_per_pass  = S(0.3);    ///< a hop counts if its slope reaches this a pass
    S    linearity_db        = S(3);      ///< and its fit's RMS residual is at most this, 0 or above
    S    rise_db             = S(20);     ///< the integrated growth that trips
    bool level_catch         = true;      ///< the level catch on
    S    ceiling_db          = S(-6);     ///< a hop's power that trips, dB re 1
    S    level_db            = S(25);     ///< a hop over the programme level by this trips
    S    level_prominence_db = S(18);     ///< gated on the peak band's prominence by this
    S    program             = S(4);      ///< seconds: the programme level's time constant, above 0
    S    hold                = S(0.2);    ///< seconds: a trip holds this long after its cause, 0 or above

    /// MuTap's defaults.
    static constexpr howl_detector_spec defaults() noexcept {
        return {};
    }

    /// MuTap's guard preset's detector at `rate` and hops of `hop` frames: the defaults with the two
    /// fields the geometry forces, the highest band at most 0.45 of the rate and the growth window
    /// at least 3 hops. The window's margin is MuTap's 1e-9, or 4 epsilons where that is below the
    /// format's resolution, so the window passes the designer's own check of 3 hops in `float` too.
    static constexpr howl_detector_spec feedback(S rate, std::size_t hop) noexcept {
        howl_detector_spec spec{};
        const S            eps    = std::numeric_limits<S>::epsilon() * S(4);
        const S            margin = S(1e-9) > eps ? S(1e-9) : eps;
        const S            top    = S(0.45) * rate;
        const S            fit    = S(3) * (S(1) + margin) * static_cast<S>(hop) / rate;
        spec.f_hi_hz              = top < spec.f_hi_hz ? top : spec.f_hi_hz;
        spec.growth_window        = fit > spec.growth_window ? fit : spec.growth_window;
        return spec;
    }

    /// A copy with this `f_lo_hz`.
    constexpr howl_detector_spec with_f_lo_hz(S value) const noexcept {
        return with(*this, &howl_detector_spec::f_lo_hz, value);
    }

    /// A copy with this `f_hi_hz`.
    constexpr howl_detector_spec with_f_hi_hz(S value) const noexcept {
        return with(*this, &howl_detector_spec::f_hi_hz, value);
    }

    /// A copy with this `q`.
    constexpr howl_detector_spec with_q(S value) const noexcept {
        return with(*this, &howl_detector_spec::q, value);
    }

    /// A copy with this `attack`.
    constexpr howl_detector_spec with_attack(S value) const noexcept {
        return with(*this, &howl_detector_spec::attack, value);
    }

    /// A copy with this `release`.
    constexpr howl_detector_spec with_release(S value) const noexcept {
        return with(*this, &howl_detector_spec::release, value);
    }

    /// A copy with this `loop_period`.
    constexpr howl_detector_spec with_loop_period(S value) const noexcept {
        return with(*this, &howl_detector_spec::loop_period, value);
    }

    /// A copy with this `growth_window`.
    constexpr howl_detector_spec with_growth_window(S value) const noexcept {
        return with(*this, &howl_detector_spec::growth_window, value);
    }

    /// A copy with this `prominence_db`.
    constexpr howl_detector_spec with_prominence_db(S value) const noexcept {
        return with(*this, &howl_detector_spec::prominence_db, value);
    }

    /// A copy with this `growth_db_per_pass`.
    constexpr howl_detector_spec with_growth_db_per_pass(S value) const noexcept {
        return with(*this, &howl_detector_spec::growth_db_per_pass, value);
    }

    /// A copy with this `linearity_db`.
    constexpr howl_detector_spec with_linearity_db(S value) const noexcept {
        return with(*this, &howl_detector_spec::linearity_db, value);
    }

    /// A copy with this `rise_db`.
    constexpr howl_detector_spec with_rise_db(S value) const noexcept {
        return with(*this, &howl_detector_spec::rise_db, value);
    }

    /// A copy with this `level_catch`.
    constexpr howl_detector_spec with_level_catch(bool value) const noexcept {
        return with(*this, &howl_detector_spec::level_catch, value);
    }

    /// A copy with this `ceiling_db`.
    constexpr howl_detector_spec with_ceiling_db(S value) const noexcept {
        return with(*this, &howl_detector_spec::ceiling_db, value);
    }

    /// A copy with this `level_db`.
    constexpr howl_detector_spec with_level_db(S value) const noexcept {
        return with(*this, &howl_detector_spec::level_db, value);
    }

    /// A copy with this `level_prominence_db`.
    constexpr howl_detector_spec with_level_prominence_db(S value) const noexcept {
        return with(*this, &howl_detector_spec::level_prominence_db, value);
    }

    /// A copy with this `program`.
    constexpr howl_detector_spec with_program(S value) const noexcept {
        return with(*this, &howl_detector_spec::program, value);
    }

    /// A copy with this `hold`.
    constexpr howl_detector_spec with_hold(S value) const noexcept {
        return with(*this, &howl_detector_spec::hold, value);
    }
};


/// The numbers a howl detector runs, in frames, hops, coefficients and ratios: what its designer
/// makes of a spec at a rate and a hop, or a table.
template <typename S>
struct howl_detector_numbers {
    S             rate;               ///< hertz
    std::uint32_t hop;                ///< frames a decision
    S             low_octaves;        ///< the lowest band's centre, log2 of its fraction of Nyquist
    S             high_octaves;       ///< the highest's, above the lowest and below 0
    S             q;                  ///< each resonator's Q
    S             attack;             ///< an envelope's coefficient a frame while it rises, in [0, 1)
    S             release;            ///< while it falls
    std::uint32_t slots;              ///< hops a line is fitted over, 3 at least
    S             loop_frames;        ///< frames round the loop
    S             growth_db_per_pass; ///< dB a pass
    S             growth_per_hop;     ///< dB a hop: the pass's growth times the hop over the loop
    S             prominence;         ///< a prominent band's amplitude over the others' mean
    S             linearity;          ///< the fit's sum of squared residuals at most, dB squared
    S             rise_db;            ///< the integrated rise that trips
    bool          level_catch;        ///< the level catch on
    S             ceiling;            ///< a hop's mean square that trips
    S             level;              ///< a hop's power over the programme level that trips
    S             level_prominence;   ///< the peak band's amplitude ratio that gates it
    S             program_step;       ///< the programme level's step a hop toward the power
    std::uint32_t hold_hops;          ///< hops a trip holds after its cause
    S             confidence_attack;  ///< the confidence's coefficient a hop toward 1
    S             confidence_release; ///< toward 0
};


/// What a howl detector reads on one channel at its last hop.
template <typename S>
struct howl_reading {
    howl_trigger  trigger;    ///< the verdict's path; none, no verdict
    bool          tripped;    ///< a verdict this hop or within the hold
    std::uint32_t peak_band;  ///< the loudest band
    std::uint32_t line_band;  ///< the band of the largest rise; the peak where none grows
    S             prominence; ///< the peak band's amplitude over the others' mean
    S             growth;     ///< the peak band's slope, dB a hop; 0 until the ring is full
    S             rise;       ///< the largest integrated rise, dB; 0 where none grows
    S             power;      ///< the hop's mean square, plus 1e-30
    S             level;      ///< the hop's power over the programme level
    S             confidence; ///< the verdict's follower, from 0 to 1
};


namespace detail {

    /// What one channel of a howl detector remembers beside its arrays.
    template <typename T>
    struct howl_scalars {
        T             hop_sq;     ///< the hop's sum of squares so far
        T             program;    ///< the programme level
        T             prominence; ///< the peak band's
        T             growth;     ///< the peak band's slope
        T             max_rise;   ///< the largest rise
        T             power;      ///< the last hop's mean square
        T             level;      ///< its power over the programme
        T             confidence; ///< the verdict's follower
        std::uint32_t pos;        ///< frames into the hop
        std::uint32_t ring_pos;   ///< the ring's next slot
        std::uint32_t ring_count; ///< slots filled, to the window
        std::uint32_t hold_left;  ///< hops of hold left
        std::uint32_t peak_band;  ///< the loudest band
        std::uint32_t line_band;  ///< the band of the largest rise
        howl_trigger  trigger;    ///< the last verdict's path
        bool          program_ok; ///< the programme level begun
        bool          raw;        ///< a verdict this hop
        bool          tripped;    ///< a verdict this hop or within the hold
    };

    /// One channel's arrays and scalars, as the compiled core reads them.
    template <typename T>
    struct howl_view {
        T*               a1;          ///< each band's feedback, z^-1
        T*               a2;          ///< z^-2
        T*               g;           ///< its gain
        T*               w1;          ///< its recursion, a frame ago
        T*               w2;          ///< two
        T*               env;         ///< its envelope
        T*               level;       ///< its level this hop, dB
        T*               prominence;  ///< its prominence this hop, an amplitude ratio
        T*               ring;        ///< the line levels, slot by slot, `bands` a slot
        T*               rise;        ///< its rise this hop
        T*               rise_before; ///< the hop before's
        T*               weights;     ///< the slope's weight of each slot
        howl_scalars<T>* scalars;     ///< the rest
        std::size_t      bands;       ///< its bands
    };

    // The compiled core (src/howl_detector.cpp), in float and in double, each in its own type.

    /// The numbers of `spec` at `rate` and `hop`, by the target's library in T, or the refusal.
    template <typename T>
    expected<howl_detector_numbers<T>, status> howl_designed(const howl_detector_spec<T>& spec, T rate,
                                                             std::size_t hop) noexcept;

    /// Whether every one of `bands` resonators the numbers give is stable as T rounds it.
    template <typename T>
    bool howl_stable(const howl_detector_numbers<T>& numbers, std::size_t bands) noexcept;

    /// The coefficients and the slope's weights computed, and the channel cleared.
    template <typename T>
    void howl_reset(const howl_detector_numbers<T>& numbers, const howl_view<T>& v) noexcept;

    /// `frames` values `stride` apart through the bank, a decision at each hop's end: the hops
    /// completed.
    template <typename T>
    std::uint32_t howl_run(const howl_detector_numbers<T>& numbers, const howl_view<T>& v, const T* in,
                           std::size_t frames, std::size_t stride) noexcept;

    /// 20 log10 x by catenae's log2: x's exponent, and its mantissa's top 32 bits through
    /// `log2_q7_24`; a value not finite returned as it is.
    template <typename T>
    T howl_amplitude_db(T x) noexcept;

/// Each function above in T, declared: compiled in the core in float and in double.
#define CATENAE_HOWL_DETECTOR_EXTERN(T)                                                                                \
    extern template expected<howl_detector_numbers<T>, status> howl_designed<T>(const howl_detector_spec<T>&, T,       \
                                                                                std::size_t) noexcept;                 \
    extern template bool          howl_stable<T>(const howl_detector_numbers<T>&, std::size_t) noexcept;               \
    extern template void          howl_reset<T>(const howl_detector_numbers<T>&, const howl_view<T>&) noexcept;        \
    extern template std::uint32_t howl_run<T>(const howl_detector_numbers<T>&, const howl_view<T>&, const T*,          \
                                              std::size_t, std::size_t) noexcept;                                      \
    extern template T             howl_amplitude_db<T>(T) noexcept;

    CATENAE_HOWL_DETECTOR_EXTERN(float)
    CATENAE_HOWL_DETECTOR_EXTERN(double)

#undef CATENAE_HOWL_DETECTOR_EXTERN

    /// Whether a table's numbers are in their ranges.
    template <typename T>
    constexpr bool howl_valid(const howl_detector_numbers<T>& n) noexcept {
        const auto in    = [](T v, T lo, T hi) { return v >= lo && v <= hi; };
        const T    big   = std::numeric_limits<T>::max();
        const bool edges = in(n.low_octaves, -big, T(0)) && in(n.high_octaves, -big, T(0))
                           && n.low_octaves < n.high_octaves && n.high_octaves < T(0);
        return in(n.rate, std::numeric_limits<T>::min(), big) && n.hop >= 1u && edges && in(n.q, T(0), big)
               && n.q > T(0) && in(n.attack, T(0), T(1)) && n.attack < T(1) && in(n.release, T(0), T(1))
               && n.release < T(1) && n.slots >= 3u && in(n.loop_frames, T(0), big) && n.loop_frames > T(0)
               && in(n.growth_db_per_pass, -big, big) && in(n.growth_per_hop, -big, big) && in(n.prominence, T(0), big)
               && in(n.linearity, T(0), big) && in(n.rise_db, -big, big) && in(n.ceiling, T(0), big)
               && in(n.level, T(0), big) && in(n.level_prominence, T(0), big) && in(n.program_step, T(0), T(1))
               && in(n.confidence_attack, T(0), T(1)) && in(n.confidence_release, T(0), T(1));
    }

} // namespace detail


/// A howl detector's design in S: made only by `from_spec()` or `from_table()`.
template <typename S>
class howl_detector_design {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "catenae: a howl detector is float or double");

  public:
    using spec_type    = howl_detector_spec<S>;    ///< what from_spec() takes
    using numbers_type = howl_detector_numbers<S>; ///< what it runs

    /// The design of `spec` at `rate` and a hop of `hop` frames, or its status. Outside the audio
    /// path.
    static expected<howl_detector_design, status> from_spec(const spec_type& spec, S rate, std::size_t hop) noexcept {
        const expected<numbers_type, status> n = detail::howl_designed(spec, rate, hop);
        if (!n) {
            return unexpected(n.error());
        }
        return howl_detector_design(*n);
    }

    /// A design from its numbers, checked: a table that fails does not initialise a constant; at
    /// run time it reaches the handler.
    static constexpr howl_detector_design from_table(const numbers_type& numbers) noexcept {
        detail::check_always(detail::howl_valid(numbers), check::table_rejected);
        return howl_detector_design(numbers);
    }

    /// The numbers it runs.
    constexpr const numbers_type& numbers() const noexcept {
        return m_numbers;
    }

    /// The same design reading a loop of `frames` frames, round trip: the growth a hop follows it,
    /// computed through seconds as `from_spec()` computes it, so a loop of `frames` is a spec's
    /// period of `frames / rate` bit for bit.
    constexpr howl_detector_design with_loop_period(std::uint32_t frames) const noexcept {
        howl_detector_design d     = *this;
        const S              tick  = static_cast<S>(m_numbers.hop) / m_numbers.rate;
        const S              loop  = static_cast<S>(frames) / m_numbers.rate;
        d.m_numbers.loop_frames    = loop * m_numbers.rate;
        d.m_numbers.growth_per_hop = m_numbers.growth_db_per_pass * tick / loop;
        return d;
    }

  private:
    constexpr explicit howl_detector_design(const numbers_type& numbers) noexcept
    : m_numbers(numbers) {}

    numbers_type m_numbers;
};


/// A howl detector over a `port<S, Ch>`, `Bands` resonators, a decision every `Hop` frames and a
/// line fitted over at most `Slots` hops.
template <typename S, std::size_t Ch, std::size_t Bands = 32, std::size_t Hop = 64, std::size_t Slots = 64>
class howl_detector {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "catenae: a howl detector is float or double");
    static_assert(Ch >= 1, "catenae: a howl detector has a channel at least");
    static_assert(Bands >= 3, "catenae: a howl detector has three bands at least");
    static_assert(Hop >= 1 && Hop <= std::size_t{1} << 31u, "catenae: a howl detector's hop is 1 to 2^31 frames");
    static_assert(Slots >= 3, "catenae: a howl detector fits a line over three hops at least");

  public:
    using input_port                           = port<S, Ch>;                  ///< what it reads
    using value_type                           = S;                            ///< a sample
    using design_type                          = howl_detector_design<S>;      ///< what it is configured by
    using spec_type                            = howl_detector_spec<S>;        ///< what from_spec() takes
    using numbers_type                         = howl_detector_numbers<S>;     ///< what it runs
    using reading_type                         = howl_reading<S>;              ///< a channel's reading
    using result_type                          = std::array<reading_type, Ch>; ///< each channel's
    static constexpr std::size_t hop_frames    = Hop;                          ///< a result every Hop frames
    static constexpr std::size_t window_frames = Hop;   ///< the envelopes, the ring and the programme hold the rest
    static constexpr std::size_t bands         = Bands; ///< its resonators

    /// One channel's: each band's coefficients, recursion, envelope, level, prominence and rise,
    /// the ring of line levels, the slope's weights, and the decision's scalars.
    struct channel {
        std::array<S, Bands>         a1;          ///< each band's feedback, z^-1
        std::array<S, Bands>         a2;          ///< z^-2
        std::array<S, Bands>         g;           ///< its gain
        std::array<S, Bands>         w1;          ///< its recursion, a frame ago
        std::array<S, Bands>         w2;          ///< two
        std::array<S, Bands>         env;         ///< its envelope
        std::array<S, Bands>         level;       ///< its level this hop, dB
        std::array<S, Bands>         prominence;  ///< its prominence this hop
        std::array<S, Slots * Bands> ring;        ///< the line levels, slot by slot
        std::array<S, Bands>         rise;        ///< its rise this hop
        std::array<S, Bands>         rise_before; ///< the hop before's
        std::array<S, Slots>         weights;     ///< the slope's weight of each slot
        detail::howl_scalars<S>      scalars;     ///< the decision's
    };

    /// Each channel's, and the hops completed since reset.
    struct state {
        std::array<channel, Ch> channels; ///< each channel's
        std::uint32_t           ready;    ///< results since reset, wrapping
    };

    /// A detector of `design`, whose hop must be `Hop` and window at most `Slots` hops.
    explicit constexpr howl_detector(const design_type& design) noexcept
    : m_design(design) {}

    /// The detector of `spec` at `rate`, or its status: the designer's, `out_of_range` for a
    /// window past `Slots` hops or a band its type cannot hold stable. Outside the audio path.
    static expected<howl_detector, status> from_spec(const spec_type& spec, S rate) noexcept {
        const expected<design_type, status> d = design_type::from_spec(spec, rate, Hop);
        if (!d) {
            return unexpected(d.error());
        }
        if (d->numbers().slots > Slots || !detail::howl_stable(d->numbers(), Bands)) {
            return unexpected(status::out_of_range);
        }
        return howl_detector(*d);
    }

    /// A detector from a table, checked: its numbers, its hop and its window.
    static constexpr howl_detector from_table(const numbers_type& numbers) noexcept {
        detail::check_always(numbers.hop == Hop && numbers.slots <= Slots, check::table_rejected);
        return howl_detector(design_type::from_table(numbers));
    }

    /// The design.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, from the next reset. Between calls only.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// The same detector reading a loop of `frames` frames, round trip.
    constexpr howl_detector with_loop_period(std::uint32_t frames) const noexcept {
        return howl_detector(m_design.with_loop_period(frames));
    }

    /// Every channel's coefficients computed and its decision cleared.
    void reset(state& st) const noexcept {
        for (std::size_t c = 0; c < Ch; ++c) {
            detail::howl_reset(m_design.numbers(), view(st.channels[c]));
        }
        st.ready = 0;
    }

    /// Each frame through each channel's bank; a decision at each hop's end.
    void analyze(state& st, span<const S> in) const noexcept {
        const std::size_t frames = in.size() / Ch;
        std::uint32_t     hops   = 0;
        for (std::size_t c = 0; c < Ch; ++c) {
            hops = detail::howl_run(m_design.numbers(), view(st.channels[c]), in.data() + c, frames, Ch);
        }
        st.ready += hops;
    }

    /// One channel's `frames` values `stride` apart: the guard's entry, for a detector of one
    /// channel.
    void run(state& st, const S* in, std::size_t frames, std::size_t stride) const noexcept {
        static_assert(Ch == 1, "catenae: the guard runs a detector of one channel");
        st.ready += detail::howl_run(m_design.numbers(), view(st.channels[0]), in, frames, stride);
    }

    /// Each channel's reading at its last hop.
    result_type result(const state& st) const noexcept {
        result_type r{};
        for (std::size_t c = 0; c < Ch; ++c) {
            const detail::howl_scalars<S>& s = st.channels[c].scalars;
            r[c]                             = {s.trigger, s.tripped,  s.peak_band, s.line_band, s.prominence,
                                                s.growth,  s.max_rise, s.power,     s.level,     s.confidence};
        }
        return r;
    }

    /// Results since reset, a count that wraps.
    std::uint32_t results_ready(const state& st) const noexcept {
        return st.ready;
    }

    /// Channel `c`'s last verdict's path.
    howl_trigger trigger(const state& st, std::size_t c = 0) const noexcept {
        return st.channels[c].scalars.trigger;
    }

    /// Whether channel `c`'s last verdict came by the level catch: the ceiling or the level path,
    /// or, beside a growth verdict, the level catch's own test on the same hop.
    bool caught(const state& st, std::size_t c = 0) const noexcept {
        const detail::howl_scalars<S>& s   = st.channels[c].scalars;
        const numbers_type&            n   = m_design.numbers();
        bool                           now = s.trigger == howl_trigger::ceiling || s.trigger == howl_trigger::level;
        if (s.trigger == howl_trigger::growth && n.level_catch) {
            now = s.power >= n.ceiling || (s.level >= n.level && s.prominence >= n.level_prominence);
        }
        return now;
    }

    /// Whether channel `c` had a verdict on its last hop, its hold aside.
    bool verdict(const state& st, std::size_t c = 0) const noexcept {
        return st.channels[c].scalars.raw;
    }

    /// Channel `c`'s last hop's mean square: what the guard orders its microphones by.
    S power(const state& st, std::size_t c = 0) const noexcept {
        return st.channels[c].scalars.power;
    }

    /// Channel `c`'s loudest band.
    std::size_t peak_band(const state& st, std::size_t c = 0) const noexcept {
        return st.channels[c].scalars.peak_band;
    }

    /// Band `b`'s envelope on channel `c`.
    S band_level(const state& st, std::size_t b, std::size_t c = 0) const noexcept {
        return st.channels[c].env[b];
    }

    /// Band `b`'s centre in hertz, as `reset()` places it. Off the audio path.
    S band_hz(std::size_t b) const noexcept {
        const numbers_type& n = m_design.numbers();
        const S             t = static_cast<S>(b) / static_cast<S>(Bands - 1);
        return std::exp2(n.low_octaves + (n.high_octaves - n.low_octaves) * t) * n.rate / S(2);
    }

    /// 20 log10 of an amplitude ratio, a prominence. Off the audio path.
    static S amplitude_db(S x) noexcept {
        return S(20) * std::log10(x);
    }

    /// 10 log10 of a power or a power ratio, a reading's power or level. Off the audio path.
    static S power_db(S x) noexcept {
        return S(10) * std::log10(x);
    }

  private:
    /// A channel's arrays as the compiled core reads them.
    static detail::howl_view<S> view(channel& ch) noexcept {
        return {ch.a1.data(),          ch.a2.data(),      ch.g.data(),          ch.w1.data(),   ch.w2.data(),
                ch.env.data(),         ch.level.data(),   ch.prominence.data(), ch.ring.data(), ch.rise.data(),
                ch.rise_before.data(), ch.weights.data(), &ch.scalars,          Bands};
    }

    design_type m_design;
};


template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Hop, std::size_t Slots>
struct is_analyzer<howl_detector<S, Ch, Bands, Hop, Slots>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_HOWL_DETECTOR_H
