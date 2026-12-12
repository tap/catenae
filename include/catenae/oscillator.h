/// @file oscillator.h
/// @brief `oscillator`: a saw, a pulse, a triangle or a sine, its edges band-limited, with a
/// frequency control and sync; a generator.
///
/// `oscillator<S, Ch, Control>` writes one shape, the same sample on every channel, from a 32-bit
/// phase that wraps. Its design (`oscillator_design<S>`) holds the shape, a frequency in cycles per
/// sample taken as `tone` takes one, the amplitude, the phase a reset starts at and a pulse's
/// width. A saw rises from -1 to 1, a pulse is 1 for its width and -1 after, a triangle rises from
/// -1 at phase 0 to 1 at a half, each times the amplitude. Each edge, a step or a turn of the
/// slope, is the shape convolved with a triangle two frames wide, placed at its fraction of a frame
/// on the two samples either side: no delay, no sample past the amplitude in exact arithmetic, the
/// shape's own mean, and a harmonic at f drooping by sinc^2(f / fs): Välimäki and Huovilainen's
/// step (2007) and Esqueda, Välimäki and Bilbao's ramp (2015), each on two samples. The sine is
/// `tone`'s series on the same phase, so the free sine is `tone` bit for bit. `Control` is a set:
/// `frequency`, a control of `unit::frequency`, a fraction of Nyquist, whose value is each frame's
/// increment, through zero where it is negative; `sync`, a sync source's phase, `unit::phase`,
/// which restarts the synced oscillator at its design's phase, its step and its turn corrected,
/// where the source rises through 0 the short way; or both, in that order. A controlled oscillator
/// rests where its control's conversion of the design's frequency puts it, `rest_frequency()`. A
/// `phasor` is the sync source whose restart falls in the frame it wraps in. The clamp at the
/// amplitude is for the last rounding, a design set between calls, a bare change as `reset` is, and
/// a synced sine. For fewer aliases, run it at twice the rate into `down2`, or the cheaper
/// `iir_down2`.
///
/// | Contract  |                                                                                      |
/// |-----------|--------------------------------------------------------------------------------------|
/// | Ports     | `port<S, Ch>` out; controls of `unit::frequency`, then `unit::phase`, by `Control`   |
/// | Configured| an `oscillator_design<S>`; `set_design()` between calls keeps the running phase      |
/// | State     | the phase, a frame's carry, the last increment and source, and a first-frame flag    |
/// | Latency   | none: an edge is written in the frame it falls after, and a control acts at once     |
/// | Bound     | the amplitude, by the kernel for a straight shape within the last rounding           |
/// | Response  | a harmonic at f is the shape's times sinc^2(f / fs): -3.30 dB at 16 kHz of 48 kHz    |
/// | Controls  | frequency on [-1, 1], clamped, 0 for not a number; phase on [-1, 1), wrapped         |
/// | Formats   | float and double; a fixed format is reached through `convert`                        |
/// | Limits    | the lines; a synced sine; twice the rate; a design made at run time; a phasor's word |
///
/// Its requirements, @reqref{CAT-OSCILLATOR-001} to @reqref{CAT-OSCILLATOR-019}, are in
/// `requirements/oscillator.sdoc`, its limits @reqref{CAT-OSCILLATOR-012} to
/// @reqref{CAT-OSCILLATOR-018}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_OSCILLATOR_H
#define CATENAE_OSCILLATOR_H

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/compiler.h"
#include "catenae/detail/oscillator_kernel.h"
#include "catenae/generator_traits.h"
#include "catenae/namespace.h"
#include "catenae/port.h"
#include "catenae/span.h"
#include "catenae/tone.h"
#include "catenae/unit.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// Which shape an oscillator writes.
enum class oscillator_shape : std::uint8_t { saw, pulse, triangle, sine };

/// Which controls an oscillator takes: a set, each control a bit.
enum class oscillator_control : std::uint8_t { none = 0, frequency = 1, sync = 2 };


/// Both of two sets of controls.
constexpr oscillator_control operator|(oscillator_control a, oscillator_control b) noexcept {
    return static_cast<oscillator_control>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}


/// How an oscillator band-limits an edge: the two-point polynomial, the only one so far.
enum class oscillator_kernel : std::uint8_t { two_point };


/// What an oscillator is configured with. An aggregate, a saw of frequency 0, amplitude 1, phase
/// 0 and width a half unless given, and what `oscillator<S, Ch, ...>::design()` returns.
template <typename S>
struct oscillator_design {
    oscillator_shape shape     = oscillator_shape::saw; ///< what it writes
    double           frequency = 0.0;                   ///< cycles per sample, signed, taken modulo 1 as `tone`'s
    S                amplitude = S{1};                  ///< the peak; a negative one inverts the shape
    double           phase     = 0.0;                   ///< cycles: where a reset starts, and a restart
    double           width     = 0.5;                   ///< a pulse's high part of its cycle

    /// A copy with this `shape`.
    constexpr oscillator_design with_shape(oscillator_shape value) const noexcept {
        return with(*this, &oscillator_design::shape, value);
    }

    /// A copy with this `frequency`.
    constexpr oscillator_design with_frequency(double value) const noexcept {
        return with(*this, &oscillator_design::frequency, value);
    }

    /// A copy with this `amplitude`.
    constexpr oscillator_design with_amplitude(S value) const noexcept {
        return with(*this, &oscillator_design::amplitude, value);
    }

    /// A copy with this `phase`.
    constexpr oscillator_design with_phase(double value) const noexcept {
        return with(*this, &oscillator_design::phase, value);
    }

    /// A copy with this `width`.
    constexpr oscillator_design with_width(double value) const noexcept {
        return with(*this, &oscillator_design::width, value);
    }
};


namespace detail {

    /// Whether a set takes a control.
    constexpr bool oscillator_takes(oscillator_control set, oscillator_control one) noexcept {
        return (static_cast<unsigned>(set) & static_cast<unsigned>(one)) != 0u;
    }

    /// Whether a set names only controls an oscillator has.
    constexpr bool oscillator_known(oscillator_control set) noexcept {
        return (static_cast<unsigned>(set) & ~3u) == 0u;
    }

    /// An oscillator's `controls`, in the order of the bits; the free one has no such member.
    template <typename S, oscillator_control Control>
    struct oscillator_controls {};

    template <typename S>
    struct oscillator_controls<S, oscillator_control::frequency> {
        using controls = control_list<control_port_for<S, unit::frequency>>; ///< the frequency
    };

    template <typename S>
    struct oscillator_controls<S, oscillator_control::sync> {
        using controls = control_list<control_port_for<S, unit::phase>>; ///< the sync source's phase
    };

    template <typename S>
    struct oscillator_controls<S, oscillator_control::frequency | oscillator_control::sync> {
        using controls = control_list<control_port_for<S, unit::frequency>, control_port_for<S, unit::phase>>; ///< both
    };

} // namespace detail


/// A saw, a pulse, a triangle or a sine on every channel of a `port<S, Ch>`, its edges
/// band-limited by the two-point kernel, with the controls `Control` names.
template <typename S, std::size_t Ch, oscillator_control Control = oscillator_control::none,
          oscillator_kernel Kernel = oscillator_kernel::two_point>
class oscillator : public detail::oscillator_controls<S, Control> {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "catenae: an oscillator is float or double; a fixed format is reached through convert");
    static_assert(Ch >= 1, "catenae: an oscillator writes at least one channel");
    static_assert(detail::oscillator_known(Control),
                  "catenae: an oscillator's controls are oscillator_control::frequency and oscillator_control::sync");
    static_assert(Kernel == oscillator_kernel::two_point, "catenae: an oscillator's kernel is two_point");

    static constexpr bool k_frequency = detail::oscillator_takes(Control, oscillator_control::frequency);
    static constexpr bool k_sync      = detail::oscillator_takes(Control, oscillator_control::sync);

  public:
    using output_port = port<S, Ch>;          ///< what it writes
    using value_type  = S;                    ///< float or double
    using design_type = oscillator_design<S>; ///< what it is configured with

    /// Where it is: the phase, what the frame before left for this one, the last increment and
    /// the sync source's last word, and whether no frame has run since a reset.
    struct state {
        std::uint32_t phase;     ///< 2^32 to a cycle
        S             carry;     ///< what the last frame's edge left for the next sample
        std::int32_t  increment; ///< the last frame's
        std::int32_t  source;    ///< the sync source's last word
        std::uint32_t fresh;     ///< 1 from a reset until a frame has run
    };

    /// An oscillator of a design.
    explicit constexpr oscillator(const design_type& design) noexcept
    : m_rows(detail::oscillator_rows_of<S>(kind(design.shape), design.amplitude,
                                           detail::oscillator_width_word(design.width)))
    , m_word(detail::tone_phase(design.frequency))
    , m_increment(k_frequency ? detail::oscillator_rest<S>(static_cast<std::int32_t>(m_word))
                              : static_cast<std::int32_t>(m_word))
    , m_start(detail::tone_phase(design.phase))
    , m_width(detail::oscillator_width_word(design.width))
    , m_amplitude(design.amplitude)
    , m_shape(design.shape) {}

    /// A saw of `frequency` cycles per sample and `amplitude`.
    explicit constexpr oscillator(double frequency, S amplitude = S{1}) noexcept
    : oscillator(design_type{oscillator_shape::saw, frequency, amplitude}) {}

    /// The design as realised: its frequency, phase and width multiples of 2^-32 below 1.
    constexpr design_type design() const noexcept {
        return {m_shape, static_cast<double>(m_word) / detail::k_oscillator_cycle, m_amplitude,
                static_cast<double>(m_start) / detail::k_oscillator_cycle,
                static_cast<double>(m_width) / detail::k_oscillator_cycle};
    }

    /// A new design, between calls: the shape, the width, the amplitude and a free oscillator's
    /// frequency from the next frame, the running phase carrying on; a bare change.
    constexpr void set_design(const design_type& design) noexcept {
        *this = oscillator(design);
    }

    /// The increment the design's frequency is realised as, a signed word; with a frequency
    /// control, where that control rests.
    constexpr std::int32_t increment() const noexcept {
        return m_increment;
    }

    /// Where a frequency control rests: the value whose conversion is `increment()`, exactly.
    constexpr S rest_frequency() const noexcept {
        return detail::oscillator_control_of<S>(m_increment);
    }

    /// At the design's phase, nothing carried, and no frame run.
    void reset(state& st) const noexcept {
        st.phase     = m_start;
        st.carry     = S{0};
        st.increment = m_increment;
        st.source    = 0;
        st.fresh     = 1;
    }

    /// Fills `out` with the next frames: the free oscillator.
    template <oscillator_control C = Control, std::enable_if_t<C == oscillator_control::none, int> = 0>
    void generate(state& st, span<S> out) const noexcept {
        run(st, out.data(), out.size() / Ch, nullptr, nullptr);
    }

    /// With its one control: a frequency, or a sync source's phase.
    template <oscillator_control C                                                                       = Control,
              std::enable_if_t<C == oscillator_control::frequency || C == oscillator_control::sync, int> = 0>
    void generate(state& st, span<S> out, span<const S> control) const noexcept {
        run(st, out.data(), out.size() / Ch, k_frequency ? control.data() : nullptr, k_sync ? control.data() : nullptr);
    }

    /// With both, the frequency first.
    template <oscillator_control C                                                                   = Control,
              std::enable_if_t<C == (oscillator_control::frequency | oscillator_control::sync), int> = 0>
    void generate(state& st, span<S> out, span<const S> frequency, span<const S> sync) const noexcept {
        run(st, out.data(), out.size() / Ch, frequency.data(), sync.data());
    }

    /// Every control held: the last frame's increment, or before any frame the design's rest,
    /// and a sync source that stands still.
    template <oscillator_control C = Control, std::enable_if_t<C != oscillator_control::none, int> = 0>
    void generate_held(state& st, span<S> out) const noexcept {
        run(st, out.data(), out.size() / Ch, nullptr, nullptr);
    }

  private:
    using rows = detail::oscillator_rows<S>;
    using pair = detail::oscillator_pair<S>;

    /// The straight shapes' index for their rows: a saw 0, a pulse 1, a triangle 2.
    static constexpr unsigned kind(oscillator_shape shape) noexcept {
        return shape == oscillator_shape::pulse ? 1u : (shape == oscillator_shape::triangle ? 2u : 0u);
    }


    static S magnitude_of(S amplitude) noexcept {
        return amplitude < S{0} ? -amplitude : amplitude;
    }

    /// Within the amplitude's magnitude: a negative amplitude inverts the shape.
    static S clamped(S y, S bound) noexcept {
        return y > bound ? bound : (y < -bound ? -bound : y);
    }

    static void write(S* out, std::size_t frame, S y) noexcept {
        for (std::size_t c = 0; c < Ch; ++c) {
            out[frame * Ch + c] = y;
        }
    }

    /// The increment a call starts from: the design's, or with a frequency control the last
    /// frame's, and the design's rest as it now is where no frame has run since a reset.
    std::int32_t starting_increment(const state& st) const noexcept {
        if constexpr (k_frequency) {
            return st.fresh != 0u ? m_increment : st.increment;
        }
        else {
            return m_increment;
        }
    }

    void run(state& st, S* out, std::size_t frames, const S* fc, const S* sc) const noexcept {
        if (m_shape == oscillator_shape::sine) {
            run_sine(st, out, frames, fc, sc);
        }
        else if (m_shape == oscillator_shape::saw) {
            run_straight<true>(st, out, frames, fc, sc);
        }
        else {
            run_straight<false>(st, out, frames, fc, sc);
        }
    }

    /// What a call carries from frame to frame.
    struct cursor {
        std::uint32_t u;        ///< the phase
        S             carry;    ///< what an edge left the next frame
        bool          pending;  ///< whether it left anything, a zero's sign and all
        std::int32_t  inc;      ///< this frame's increment
        std::int32_t  inc_prev; ///< the frame before's
        std::int32_t  m_prev;   ///< the sync source's phase the frame before
        bool          below;    ///< whether the phase is below the width
    };

    /// A call's cursor from the state; a straight call sets `below` itself.
    cursor start(const state& st) const noexcept {
        const std::int32_t inc = starting_increment(st);
        return cursor{st.phase, st.carry, detail::oscillator_nonzero(st.carry), inc, inc, st.source, true};
    }

    static void finish(state& st, const cursor& c, std::size_t frames) noexcept {
        st.phase     = c.u;
        st.carry     = c.carry;
        st.increment = c.inc;
        st.source    = c.m_prev;
        st.fresh     = frames != 0 ? 0u : st.fresh;
    }

    /// The straight shapes; `One` for a saw, which has no second segment. A frame that no edge,
    /// no turn and no restart touches is the shape's own value, within the amplitude as it is
    /// computed, and is not clamped. With no control read the loop runs from edge to edge.
    template <bool One>
    void run_straight(state& st, S* out, std::size_t frames, const S* fc, const S* sc) const noexcept {
        const S bound = magnitude_of(m_amplitude);
        cursor  c     = start(st);
        c.below       = One || c.u < m_rows.width;
        if constexpr (k_frequency) {
            if (st.fresh != 0u && fc != nullptr && frames != 0) {
                c.inc_prev = detail::oscillator_increment(fc[0]); // the first frame turns nothing
            }
        }
        const bool steady = fc == nullptr && sc == nullptr;
        for (std::size_t n = 0; n < frames; ++n) {
            if (steady && !c.pending) { // to the frame that passes the next edge, which runs below
                n = run_clear<One>(c, out, n, frames);
                if (n == frames) {
                    break;
                }
            }
            write(out, n, straight_frame<One>(c, n, fc, sc, bound));
        }
        finish(st, c, frames);
    }

    /// The frames from `from` that pass no edge, each the shape's own value; the frame after them.
    template <bool One>
    CATENAE_ALWAYS_INLINE std::size_t run_clear(cursor& c, S* out, std::size_t from,
                                                std::size_t frames) const noexcept {
        const std::uint32_t clear = detail::oscillator_clear_frames(c.u, c.below, !One, m_rows.width, c.inc);
        const std::size_t   stop  = frames - from > clear ? from + clear : frames;
        std::size_t         n     = from;
        for (; n < stop; ++n) {
            write(out, n, straight_value(c.u, c.below));
            c.u += static_cast<std::uint32_t>(c.inc);
        }
        return n;
    }

    template <bool One>
    CATENAE_ALWAYS_INLINE S straight_frame(cursor& c, std::size_t n, const S* fc, const S* sc, S bound) const noexcept {
        S    y       = straight_value(c.u, c.below);
        bool touched = take_carry(c, y);
        if constexpr (k_frequency) {
            follow_control(c, fc, n);
            touched = turn_slope(c, y) || touched;
        }
        S dm = S{0};
        if (source_rose(c, sc, n, dm)) {
            restart_straight<One>(c, y, dm);
            touched = true;
        }
        else {
            touched = step_straight<One>(c, y) || touched;
        }
        return touched ? clamped(y, bound) : y;
    }

    S straight_value(std::uint32_t u, bool below) const noexcept {
        return below ? m_rows.a0 + m_rows.s0 * (static_cast<S>(u) * detail::k_oscillator_scale<S>)
                     : m_rows.a1 + m_rows.s1 * (static_cast<S>(u - m_rows.width) * detail::k_oscillator_scale<S>);
    }

    /// Adds what the frame before left, and says whether it left anything.
    static CATENAE_ALWAYS_INLINE bool take_carry(cursor& c, S& y) noexcept {
        if (!c.pending) {
            return false;
        }
        y += c.carry;
        c.carry   = S{0};
        c.pending = false;
        return true;
    }

    static CATENAE_ALWAYS_INLINE void follow_control([[maybe_unused]] cursor& c, [[maybe_unused]] const S* fc,
                                                     [[maybe_unused]] std::size_t n) noexcept {
        if constexpr (k_frequency) {
            if (fc != nullptr) {
                c.inc = detail::oscillator_increment(fc[n]);
            }
        }
    }

    /// The slope turns on this sample where the increment moved: a sixth of the turn.
    CATENAE_ALWAYS_INLINE bool turn_slope(cursor& c, S& y) const noexcept {
        if (c.inc == c.inc_prev) {
            return false;
        }
        const S moved = static_cast<S>(c.inc) - static_cast<S>(c.inc_prev);
        y += (c.below ? m_rows.s0 : m_rows.s1) * (moved * detail::k_oscillator_scale<S>)*detail::k_oscillator_sixth<S>;
        c.inc_prev = c.inc;
        return true;
    }

    /// Whether the sync source rose through 0 on this frame, with the fraction of the frame after.
    static CATENAE_ALWAYS_INLINE bool source_rose([[maybe_unused]] cursor& c, [[maybe_unused]] const S* sc,
                                                  [[maybe_unused]] std::size_t n, [[maybe_unused]] S& dm) noexcept {
        if constexpr (k_sync) {
            if (sc != nullptr) {
                const std::int32_t m  = detail::oscillator_phase(sc[n]);
                const bool         up = detail::oscillator_rose(c.m_prev, m);
                if (up) {
                    dm = detail::oscillator_rise_fraction<S>(c.m_prev, m);
                }
                c.m_prev = m;
                return up;
            }
        }
        return false;
    }

    /// A frame on with no restart; an edge it passes, wrapping or crossing the width, is corrected.
    template <bool One>
    CATENAE_ALWAYS_INLINE bool step_straight(cursor& c, S& y) const noexcept {
        const std::uint32_t next       = c.u + static_cast<std::uint32_t>(c.inc);
        const bool          below_next = One || next < m_rows.width;
        bool                edge       = false;
        if (((next < c.u) != (c.inc < 0)) || below_next != c.below) {
            const pair p = detail::oscillator_edges(m_rows, c.u, c.inc, S{0}, c.inc, pair{y, S{0}});
            y            = p.now;
            c.carry      = p.next;
            c.pending    = detail::oscillator_nonzero(c.carry); // as a call's first frame finds it
            edge         = true;
        }
        c.u     = next;
        c.below = below_next;
        return edge;
    }

    /// A restart at `dm` of a frame before its end: the edges to it, its step and turn, the edges after.
    template <bool One>
    CATENAE_ALWAYS_INLINE void restart_straight(cursor& c, S& y, S dm) const noexcept {
        const rows&         r        = m_rows;
        const std::int32_t  second   = detail::oscillator_after_restart(dm, c.inc);
        const std::int32_t  first    = c.inc - second;
        pair                p        = detail::oscillator_edges(r, c.u, first, dm, c.inc, pair{y, S{0}});
        const std::uint32_t u        = c.u + static_cast<std::uint32_t>(first);
        const bool          was      = One || u < r.width;
        const bool          starts   = One || m_start < r.width;
        const S             signed_f = static_cast<S>(c.inc) * detail::k_oscillator_scale<S>;
        p         = detail::oscillator_correct(p, dm, straight_value(m_start, starts) - straight_value(u, was),
                                               ((starts ? r.s0 : r.s1) - (was ? r.s0 : r.s1)) * signed_f);
        p         = detail::oscillator_edges(r, m_start, second, S{0}, c.inc, p);
        c.u       = m_start + static_cast<std::uint32_t>(second);
        c.below   = One || c.u < r.width;
        y         = p.now;
        c.carry   = p.next;
        c.pending = detail::oscillator_nonzero(c.carry);
    }

    /// The sine: `tone`'s series on the same phase; under sync a restart's step and turn are
    /// corrected by the same kernel, and a jump in curvature is left.
    void run_sine(state& st, S* out, std::size_t frames, const S* fc, const S* sc) const noexcept {
        const S bound = magnitude_of(m_amplitude);
        cursor  c     = start(st);
        for (std::size_t n = 0; n < frames; ++n) {
            write(out, n, sine_frame(c, n, fc, sc, bound));
        }
        if constexpr (!k_sync) {
            // A type without sync makes no carry of a sine's own. What a straight design's last
            // edge left, where the design was set between calls, is this call's first frame's.
            if (detail::oscillator_nonzero(c.carry) && frames != 0) {
                write(out, 0, clamped(out[0] + c.carry, bound));
                c.carry = S{0};
            }
        }
        finish(st, c, frames);
    }

    CATENAE_ALWAYS_INLINE S sine_frame(cursor& c, std::size_t n, const S* fc, const S* sc, S bound) const noexcept {
        S    y       = sine_value(c.u);
        bool touched = false;
        if constexpr (k_sync) {
            touched = take_carry(c, y);
        }
        follow_control(c, fc, n);
        S dm = S{0};
        if (source_rose(c, sc, n, dm)) {
            const std::int32_t  second   = detail::oscillator_after_restart(dm, c.inc);
            const std::uint32_t before   = c.u + static_cast<std::uint32_t>(c.inc - second);
            const S             signed_f = static_cast<S>(c.inc) * detail::k_oscillator_scale<S>;
            const S             turn     = (slope(m_start) - slope(before)) * signed_f;
            const pair          p =
                detail::oscillator_correct(pair{y, S{0}}, dm, sine_value(m_start) - sine_value(before), turn);
            c.u       = m_start + static_cast<std::uint32_t>(second);
            y         = p.now;
            c.carry   = p.next;
            c.pending = detail::oscillator_nonzero(c.carry);
            touched   = true;
        }
        else {
            c.u += static_cast<std::uint32_t>(c.inc);
        }
        return touched ? clamped(y, bound) : y;
    }

    S sine_value(std::uint32_t u) const noexcept {
        return m_amplitude * detail::tone_sine<S>(u);
    }

    /// The sine's slope a cycle at a phase.
    S slope(std::uint32_t u) const noexcept {
        return detail::k_oscillator_two_pi<S> * m_amplitude * detail::tone_sine<S>(u + 0x40000000u);
    }

    rows             m_rows;      ///< the straight shapes' segments and edges, times the amplitude
    std::uint32_t    m_word;      ///< the design's frequency as a word
    std::int32_t     m_increment; ///< the free increment, or the frequency control's rest
    std::uint32_t    m_start;     ///< the phase a reset and a restart start at
    std::uint32_t    m_width;     ///< the design's width as a word
    S                m_amplitude; ///< the peak, signed
    oscillator_shape m_shape;     ///< what it writes
};


template <typename S, std::size_t Ch, oscillator_control Control, oscillator_kernel Kernel>
struct is_generator<oscillator<S, Ch, Control, Kernel>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_OSCILLATOR_H
