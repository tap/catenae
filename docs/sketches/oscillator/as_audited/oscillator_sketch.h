/// @file oscillator_sketch.h
/// A skeleton in C++ of the oscillator of docs/design/oscillator.md, to be checked against the
/// model (host_check.cpp) and counted on the targets (oscillator_main.cpp). Throwaway: nothing in
/// the library is built from it, and nothing is copied from it unread.
//
// Copyright 2026 Timothy Place
//
//   sketch::oscillator<S, Ch, Control, Carries>   the two-point kernel of the design's 4.4: a saw, a pulse and
//                                                 a triangle by one kernel, and a sine by the library's series;
//                                                 free, with a frequency control, with sync, with both
//   sketch::oscillator4<S, Ch, Control>           the four-point B-spline kernel beside it, a frame late: the
//                                                 straight shapes, free and with a frequency control
//   sketch::phasor<S, Control>                    a phase as a signal: the phase its frame ends at
//
// The arithmetic past the phase is in S and in the model's order of operations, so that in double,
// with contraction off, the two-point kernel is the model's kernel_run bit for bit.

#ifndef CATENAE_SKETCH_OSCILLATOR_SKETCH_H
#define CATENAE_SKETCH_OSCILLATOR_SKETCH_H

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/generator_traits.h"
#include "catenae/port.h"
#include "catenae/span.h"
#include "catenae/tone.h"

namespace sketch {


enum class shape : std::uint8_t { saw, pulse, triangle, sine };

/// Which controls an oscillator takes: a set, each control a bit (the design's 4.1).
enum class control : std::uint8_t { none = 0, frequency = 1, sync = 2 };

constexpr control operator|(control a, control b) noexcept {
    return static_cast<control>(static_cast<std::uint8_t>(a) | static_cast<std::uint8_t>(b));
}

constexpr bool takes(control set, control one) noexcept {
    return (static_cast<unsigned>(set) & static_cast<unsigned>(one)) != 0u;
}

/// Which shapes a type carries: every one, chosen by its design (the design's choice, O3); every
/// one, with a loop for the saw alone chosen once a call (a saw has no second segment to test
/// for); or one fixed in the type, which is here only to measure what the others cost an image.
enum class carries : std::uint8_t { any, saw, pulse, triangle, sine, any_loops };

/// What an oscillator is configured with.
template <typename S>
struct oscillator_design {
    shape  form      = shape::saw;
    double frequency = 0.0;  ///< cycles per sample, signed, to a half either way
    S      amplitude = S{1}; ///< the peak
    double phase     = 0.0;  ///< cycles: where a reset starts, and a restart
    double width     = 0.5;  ///< a pulse's high part of its cycle
};


namespace detail {

    inline constexpr double k_cycle = 4294967296.0;

    template <typename S>
    inline constexpr S k_scale = static_cast<S>(1.0 / 4294967296.0);

    template <typename S>
    inline constexpr S k_sixth = static_cast<S>(1.0 / 6.0);

    template <typename S>
    inline constexpr S k_two_pi = static_cast<S>(6.283185307179586476925286766559);

    /// A design's frequency as an increment: clamped to a half either way, 0 where not a number.
    constexpr std::int32_t increment_of_design(double cycles) noexcept {
        if (!(cycles == cycles)) {
            return 0;
        }
        if (cycles >= 0.5) {
            return 0x7FFFFFFF;
        }
        if (cycles <= -0.5) {
            return -0x7FFFFFFF - 1;
        }
        const double x = cycles * k_cycle;
        const auto   r = static_cast<std::int64_t>(x + (x >= 0.0 ? 0.5 : -0.5));
        return r > 0x7FFFFFFF ? 0x7FFFFFFF : static_cast<std::int32_t>(r);
    }

    /// A frequency control at or past either end of its range, or not a number.
    template <typename S>
    [[gnu::noinline]] std::int32_t increment_of_wild(S c) noexcept {
        return c >= S(1) ? 0x7FFFFFFF : (c <= S(-1) ? -0x7FFFFFFF - 1 : 0);
    }

    /// A frequency control, a fraction of Nyquist, as an increment: c times 2^31 with its fraction
    /// dropped, 2^31 - 1 at and above 1, -2^31 at and below -1, and 0 where it is not a number (O7).
    /// The sketch tells that by comparisons; the library would by the control's bits (S66).
    /// SKETCH_ROUND_CONTROL rounds to the nearest instead, for the count of what that costs.
    template <typename S>
    inline std::int32_t increment_of(S c) noexcept {
        if (c > S(-1) && c < S(1)) {
            const S x = c * S(2147483648.0);
#ifdef SKETCH_ROUND_CONTROL
            if constexpr (std::is_same<S, float>::value) {
                return static_cast<std::int32_t>(x + (x >= S(0) ? S(0.5) : S(-0.5))); // below 1 a float is at most 2^31 - 128
            }
            else {
                const auto r = static_cast<std::int64_t>(x + (x >= S(0) ? S(0.5) : S(-0.5)));
                return r > 0x7FFFFFFF ? 0x7FFFFFFF : static_cast<std::int32_t>(r);
            }
#else
            return static_cast<std::int32_t>(x);
#endif
        }
        return increment_of_wild(c);
    }

    /// A phase control out of [-1, 1), or not a number: wrapped into it, in S and with no maths
    /// library, and -1 for what is not a number or not finite. Past the last odd integer S holds,
    /// every value is an even one, whose phase is 0.
    template <typename S>
    [[gnu::noinline]] std::int32_t phase_of_wild(S c) noexcept {
        constexpr S even = std::is_same<S, float>::value ? S(16777216.0) : S(9007199254740992.0);
        if (!(c > -even && c < even)) {
            return (c >= even || c <= -even) && c - c == S(0) ? 0 : -0x7FFFFFFF - 1;
        }
        const S t     = (c + S(1)) * S(0.5);
        const S whole = std::is_same<S, float>::value ? static_cast<S>(static_cast<std::int32_t>(t))
                                                      : static_cast<S>(static_cast<std::int64_t>(t));
        const S floor = whole > t ? whole - S(1) : whole;
        const S w     = c - S(2) * floor; // on [-1, 1], 1 only by rounding
        return w >= S(1) || w < S(-1) ? -0x7FFFFFFF - 1 : static_cast<std::int32_t>(w * S(2147483648.0));
    }

    /// A phase control, half-cycles on [-1, 1), as the accumulator's signed word.
    template <typename S>
    inline std::int32_t phase_of(S c) noexcept {
        if (c >= S(-1) && c < S(1)) {
            return static_cast<std::int32_t>(c * S(2147483648.0));
        }
        return phase_of_wild(c);
    }

    /// Two straight segments over a cycle, times the amplitude, and their two edges.
    template <typename S>
    struct rows {
        S             a0, s0, a1, s1; ///< the value is a0 + s0 p before the width and a1 + s1 (p - width) from it
        S             h0, d0, h1, d1; ///< forwards through 0 and through the width: the step, the slope's change a cycle
        std::uint32_t width;          ///< where the second begins; all ones for a saw, which has none
        bool          two;            ///< whether there is a second
    };

    template <typename S>
    constexpr rows<S> rows_of(shape form, S amplitude, double width) noexcept {
        double        w = 1.0, a0 = -1.0, s0 = 2.0, a1 = 1.0, s1 = 2.0;
        std::uint32_t word = 0xFFFFFFFFu;
        bool          two  = false;
        if (form == shape::pulse) {
            const double clamped = width < 1.0 / k_cycle ? 1.0 / k_cycle : (width > 1.0 - 1.0 / k_cycle ? 1.0 - 1.0 / k_cycle : width);
            word                 = static_cast<std::uint32_t>(static_cast<std::uint64_t>(clamped * k_cycle + 0.5));
            w                    = static_cast<double>(word) / k_cycle;
            a0 = 1.0, s0 = 0.0, a1 = -1.0, s1 = 0.0, two = true;
        }
        else if (form == shape::triangle) {
            word = 0x80000000u, w = 0.5;
            a0 = -1.0, s0 = 4.0, a1 = 1.0, s1 = -4.0, two = true;
        }
        const double h0 = a0 - (a1 + s1 * (1.0 - w)), d0 = s0 - s1, h1 = a1 - (a0 + s0 * w), d1 = s1 - s0;
        rows<S>      r{static_cast<S>(a0) * amplitude, static_cast<S>(s0) * amplitude, static_cast<S>(a1) * amplitude,
                       static_cast<S>(s1) * amplitude, static_cast<S>(h0) * amplitude, static_cast<S>(d0) * amplitude,
                       static_cast<S>(h1) * amplitude, static_cast<S>(d1) * amplitude, word,
                       two};
        if (!two) { // a saw's last phase word reads the second segment: give it the first's value there
            r.a1 = r.a0 + r.s0 * (static_cast<S>(word) * k_scale<S>);
        }
        return r;
    }

    /// A count of phase that is not negative and at most 2^32 - 1, in S: through an unsigned word, which a
    /// 32-bit target with a floating-point unit converts in an instruction.
    template <typename S>
    constexpr S count(std::int64_t x) noexcept {
        return static_cast<S>(static_cast<std::uint32_t>(x));
    }

    /// An increment's magnitude.
    constexpr std::uint32_t magnitude(std::int32_t x) noexcept {
        return x < 0 ? 0u - static_cast<std::uint32_t>(x) : static_cast<std::uint32_t>(x);
    }

#ifdef SKETCH_RECORD_PEAK
    /// The largest sample before the clamp, over its amplitude: host_check's, never a target's.
    inline double g_peak = 0.0;

    template <typename S>
    inline void note_peak(S y, S amplitude) noexcept {
        const double ratio = static_cast<double>(y < S(0) ? -y : y) / static_cast<double>(amplitude);
        g_peak             = ratio > g_peak ? ratio : g_peak;
    }
#else
    template <typename S>
    constexpr void note_peak(S, S) noexcept {}
#endif

    /// This frame's sample and what it leaves for the next.
    template <typename S>
    struct pair {
        S now;
        S next;
    };

    /// An edge a fraction d of a frame before the next sample: a step h and a turn of the slope,
    /// on the two samples either side (the design's 4.4).
    template <typename S>
    inline pair<S> correct(pair<S> p, S d, S h, S turn) noexcept {
        const S rest = S(1) - d;
        p.now += h * d * d * S(0.5) + turn * d * d * d * k_sixth<S>;
        p.next += -h * rest * rest * S(0.5) + turn * rest * rest * rest * k_sixth<S>;
        return p;
    }

    /// The edges a move of `delta` from phase u passes, each corrected: `increment` is the whole
    /// frame's, and `after` the part of the frame that follows this move.
    template <typename S>
    [[gnu::noinline]] pair<S> edges(const rows<S>& r, std::uint32_t u, std::int32_t delta, S after, std::int32_t increment,
                                    pair<S> p) noexcept {
        constexpr std::int64_t one = 4294967296;
        const std::int64_t     w   = r.two ? static_cast<std::int64_t>(r.width) : one;
        const S                mag = static_cast<S>(magnitude(increment));
        const S                f   = mag * k_scale<S>;
        const std::int64_t     end = static_cast<std::int64_t>(u) + delta;
        if (delta > 0) {
            if (r.two && u < w && w <= end) {
                p = correct(p, after + count<S>(end - w) / mag, r.h1, r.d1 * f);
            }
            if (one <= end) {
                p = correct(p, after + count<S>(end - one) / mag, r.h0, r.d0 * f);
            }
            if (r.two && one + w <= end) {
                p = correct(p, after + count<S>(end - one - w) / mag, r.h1, r.d1 * f);
            }
        }
        else if (delta < 0) {
            if (r.two && end < w && w <= u) {
                p = correct(p, after + count<S>(w - end) / mag, -r.h1, r.d1 * f);
            }
            if (end < 0) {
                p = correct(p, after + count<S>(-end) / mag, -r.h0, r.d0 * f);
            }
            if (r.two && end < w - one) {
                p = correct(p, after + count<S>(w - one - end) / mag, -r.h1, r.d1 * f);
            }
        }
        return p;
    }

} // namespace detail


/// The oscillator of the design's section 4, by the two-point kernel.
template <typename S, std::size_t Ch, control Control = control::none, carries Carries = carries::any>
class oscillator {
    static constexpr bool k_frequency = takes(Control, control::frequency);
    static constexpr bool k_sync      = takes(Control, control::sync);

  public:
    using output_port = catenae::port<S, Ch>;
    using value_type  = S;
    using design_type = oscillator_design<S>;

    /// The phase, what the frame before left for this one, each control's last value, and whether
    /// no frame has run since a reset: the first frame's increment turns no slope, there being no
    /// frame before it for the slope to have turned from.
    struct state {
        std::uint32_t phase;
        S             carry;
        std::int32_t  increment;
        std::int32_t  source;
        std::uint32_t fresh;
    };

    explicit constexpr oscillator(const design_type& d) noexcept
    : m_rows(detail::rows_of<S>(fixed(d.form), d.amplitude, d.width))
    , m_increment(detail::increment_of_design(d.frequency))
    , m_start(catenae::detail::tone_phase(d.phase))
    , m_amplitude(d.amplitude)
    , m_form(fixed(d.form))
    , m_design(d) {}

    constexpr design_type design() const noexcept {
        return m_design;
    }

    constexpr void set_design(const design_type& d) noexcept {
        *this = oscillator(d);
    }

    void reset(state& st) const noexcept {
        st.phase     = m_start;
        st.carry     = S(0);
        st.increment = m_increment;
        st.source    = 0;
        st.fresh     = 1;
    }

    /// The free oscillator.
    template <control C = Control, std::enable_if_t<C == control::none, int> = 0>
    void generate(state& st, catenae::span<S> out) const noexcept {
        run(st, out.data(), out.size() / Ch, nullptr, nullptr);
    }

    /// With its one control: a frequency, or a sync source's phase.
    template <control C = Control, std::enable_if_t<C == control::frequency || C == control::sync, int> = 0>
    void generate(state& st, catenae::span<S> out, catenae::span<const S> c) const noexcept {
        run(st, out.data(), out.size() / Ch, k_frequency ? c.data() : nullptr, k_sync ? c.data() : nullptr);
    }

    /// With both, in the order of their bits.
    template <control C = Control, std::enable_if_t<C == (control::frequency | control::sync), int> = 0>
    void generate(state& st, catenae::span<S> out, catenae::span<const S> frequency, catenae::span<const S> sync) const noexcept {
        run(st, out.data(), out.size() / Ch, frequency.data(), sync.data());
    }

    /// Every control held where its last frame left it: the last increment, and a source that stands still.
    template <control C = Control, std::enable_if_t<C != control::none, int> = 0>
    void generate_held(state& st, catenae::span<S> out) const noexcept {
        run(st, out.data(), out.size() / Ch, nullptr, nullptr);
    }

  private:
    static constexpr bool k_any = Carries == carries::any || Carries == carries::any_loops;

    static constexpr shape fixed(shape form) noexcept {
        return k_any                          ? form
               : Carries == carries::saw      ? shape::saw
               : Carries == carries::pulse    ? shape::pulse
               : Carries == carries::triangle ? shape::triangle
                                              : shape::sine;
    }

    constexpr bool is_sine() const noexcept {
        return k_any ? m_form == shape::sine : Carries == carries::sine;
    }

    void run(state& st, S* out, std::size_t frames, const S* fc, const S* sc) const noexcept {
        if (is_sine()) {
            if constexpr (k_any || Carries == carries::sine) {
                run_sine(st, out, frames, fc, sc);
            }
        }
        else if constexpr (Carries == carries::any_loops) {
            if (m_form == shape::saw) {
                run_straight<true>(st, out, frames, fc, sc);
            }
            else {
                run_straight<false>(st, out, frames, fc, sc);
            }
        }
        else if constexpr (Carries != carries::sine) {
            run_straight<Carries == carries::saw>(st, out, frames, fc, sc);
        }
    }

    static S clamped(S y, S amplitude) noexcept {
        return y > amplitude ? amplitude : (y < -amplitude ? -amplitude : y);
    }

    static void write(S* out, std::size_t frame, S y) noexcept {
        for (std::size_t c = 0; c < Ch; ++c) {
            out[frame * Ch + c] = y;
        }
    }

    /// The part of a restarted frame's increment that follows the restart, rounded toward zero and
    /// never more than the increment: in float the fraction can round to 1 and the increment up.
    static std::int32_t after_restart(S dm, std::int32_t inc) noexcept {
        const std::uint32_t whole = detail::magnitude(inc);
        const auto          made  = static_cast<std::uint32_t>(dm * static_cast<S>(whole));
        const std::uint32_t part  = made > whole ? whole : made;
        return static_cast<std::int32_t>(inc >= 0 ? part : 0u - part);
    }

    /// Whether a sync source's phase rose through 0 the short way between two frames.
    static bool rose(std::int32_t before, std::int32_t now) noexcept {
        const auto step = static_cast<std::int32_t>(static_cast<std::uint32_t>(now) - static_cast<std::uint32_t>(before));
        return before < 0 && now >= 0 && step > 0;
    }

    /// The fraction of a frame that follows a sync source's rise through 0.
    static S fraction(std::int32_t before, std::int32_t now) noexcept {
        const auto step = static_cast<std::int32_t>(static_cast<std::uint32_t>(now) - static_cast<std::uint32_t>(before));
        return static_cast<S>(now) / static_cast<S>(step);
    }

    // A frame that no edge, no turn and no restart touches is the shape's own value, which is
    // within the amplitude as it is computed: it is not clamped, and nothing is added to it.
    // One is true for a loop that runs a saw alone, which has no second segment.
    template <bool One>
    void run_straight(state& st, S* out, std::size_t frames, const S* fc, const S* sc) const noexcept {
        const std::uint32_t width = m_rows.width;
        const S             a0 = m_rows.a0, s0 = m_rows.s0, a1 = m_rows.a1, s1 = m_rows.s1;
        const S             amplitude = m_amplitude;
        const auto          value     = [&](std::uint32_t u, bool below) noexcept {
            return below ? a0 + s0 * (static_cast<S>(u) * detail::k_scale<S>)
                         : a1 + s1 * (static_cast<S>(u - width) * detail::k_scale<S>);
        };
        std::uint32_t u        = st.phase;
        S             carry    = st.carry;
        bool          pending  = carry != S(0);
        std::int32_t  inc      = k_frequency ? st.increment : m_increment;
        std::int32_t  inc_prev = st.increment;
        std::int32_t  m_prev   = st.source;
        constexpr bool one     = One;
        bool           below   = one || u < width;
        if constexpr (k_frequency) {
            if (st.fresh != 0u && fc != nullptr && frames != 0) {
                inc_prev = detail::increment_of(fc[0]);
            }
        }
        for (std::size_t n = 0; n < frames; ++n) {
            S    y       = value(u, below);
            bool touched = false;
            if (pending) { // what the frame before left
                y += carry;
                carry   = S(0);
                pending = false;
                touched = true;
            }
            if constexpr (k_frequency) {
                if (fc != nullptr) {
                    inc = detail::increment_of(fc[n]);
                }
                if (inc != inc_prev) {                                              // the slope turns on this sample: a sixth of the turn
                    const S moved = static_cast<S>(inc) - static_cast<S>(inc_prev); // exact in double
                    y += (below ? s0 : s1) * (moved * detail::k_scale<S>) * detail::k_sixth<S>;
                    inc_prev = inc;
                    touched  = true;
                }
            }
            bool restart = false;
            S    dm      = S(0);
            if constexpr (k_sync) {
                if (sc != nullptr) {
                    const std::int32_t m = detail::phase_of(sc[n]);
                    if (rose(m_prev, m)) {
                        restart = true;
                        dm      = fraction(m_prev, m);
                    }
                    m_prev = m;
                }
            }
            if (!restart) {
                const std::uint32_t next       = u + static_cast<std::uint32_t>(inc);
                const bool          below_next = one || next < width;
                if (((next < u) != (inc < 0)) || below_next != below) { // it wrapped, or it passed the width
                    const detail::pair<S> p = detail::edges(m_rows, u, inc, S(0), inc, detail::pair<S>{y, S(0)});
                    y                       = p.now;
                    carry                   = p.next;
                    pending                 = true;
                    touched                 = true;
                }
                u     = next;
                below = below_next;
            }
            else {
                const std::int32_t second = after_restart(dm, inc);
                const std::int32_t first  = inc - second;
                detail::pair<S>    p      = detail::edges(m_rows, u, first, dm, inc, detail::pair<S>{y, S(0)});
                u += static_cast<std::uint32_t>(first);
                const bool was = one || u < width, starts = one || m_start < width;
                const S    signed_f = static_cast<S>(inc) * detail::k_scale<S>;
                p = detail::correct(p, dm, value(m_start, starts) - value(u, was), ((starts ? s0 : s1) - (was ? s0 : s1)) * signed_f);
                u = m_start;
                p = detail::edges(m_rows, u, second, S(0), inc, p);
                u += static_cast<std::uint32_t>(second);
                below   = one || u < width;
                y       = p.now;
                carry   = p.next;
                pending = true;
                touched = true;
            }
            detail::note_peak(y, amplitude);
            if (touched) {
                y = clamped(y, amplitude);
            }
            write(out, n, y);
        }
        st.phase     = u;
        st.carry     = carry;
        st.increment = inc;
        st.source    = m_prev;
        st.fresh     = frames != 0 ? 0u : st.fresh;
    }

    void run_sine(state& st, S* out, std::size_t frames, const S* fc, const S* sc) const noexcept {
        const S    amplitude = m_amplitude;
        const auto value     = [&](std::uint32_t u) noexcept {
            return amplitude * catenae::detail::tone_sine<S>(u);
        };
        const auto slope = [&](std::uint32_t u) noexcept { // a cycle
            return detail::k_two_pi<S> * amplitude * catenae::detail::tone_sine<S>(u + 0x40000000u);
        };
        std::uint32_t u       = st.phase;
        S             carry   = st.carry;
        bool          pending = carry != S(0);
        std::int32_t  inc     = k_frequency ? st.increment : m_increment;
        std::int32_t  m_prev  = st.source;
        for (std::size_t n = 0; n < frames; ++n) {
            S    y       = value(u);
            bool touched = false;
            if constexpr (k_sync) {
                if (pending) {
                    y += carry;
                    carry   = S(0);
                    pending = false;
                    touched = true;
                }
            }
            if constexpr (k_frequency) {
                if (fc != nullptr) {
                    inc = detail::increment_of(fc[n]);
                }
            }
            bool restart = false;
            S    dm      = S(0);
            if constexpr (k_sync) {
                if (sc != nullptr) {
                    const std::int32_t m = detail::phase_of(sc[n]);
                    if (rose(m_prev, m)) {
                        restart = true;
                        dm      = fraction(m_prev, m);
                    }
                    m_prev = m;
                }
            }
            if (!restart) {
                u += static_cast<std::uint32_t>(inc);
            }
            else { // a step and a turn of the slope, by the same kernel; a jump in curvature is left
                const std::int32_t    second   = after_restart(dm, inc);
                const std::uint32_t   before   = u + static_cast<std::uint32_t>(inc - second);
                const S               signed_f = static_cast<S>(inc) * detail::k_scale<S>;
                const detail::pair<S> p        = detail::correct(detail::pair<S>{y, S(0)}, dm, value(m_start) - value(before),
                                                                 (slope(m_start) - slope(before)) * signed_f);
                u                              = m_start + static_cast<std::uint32_t>(second);
                y                              = p.now;
                carry                          = p.next;
                pending                        = true;
                touched                        = true;
            }
            detail::note_peak(y, amplitude);
            if (touched) {
                y = clamped(y, amplitude);
            }
            write(out, n, y);
        }
        st.phase     = u;
        st.carry     = carry;
        st.increment = inc;
        st.source    = m_prev;
        st.fresh     = frames != 0 ? 0u : st.fresh;
    }

    detail::rows<S> m_rows;
    std::int32_t    m_increment;
    std::uint32_t   m_start;
    S               m_amplitude;
    shape           m_form;
    design_type     m_design;
};


/// The four-point B-spline kernel, for the count beside the two-point one: the straight shapes,
/// free or with a frequency control. An edge between frames n and n + 1 changes samples n - 1 to
/// n + 2, so frame n writes sample n - 1: it is a frame late.
template <typename S, std::size_t Ch, control Control = control::none>
class oscillator4 {
    static_assert(!takes(Control, control::sync), "the four-point sketch has no sync");
    static constexpr bool k_frequency = takes(Control, control::frequency);

  public:
    using output_port = catenae::port<S, Ch>;
    using value_type  = S;
    using design_type = oscillator_design<S>;

    struct state {
        std::uint32_t phase;
        S             held; ///< sample n - 1, with what has reached it so far
        S             p0;   ///< what has reached sample n
        S             p1;   ///< what has reached sample n + 1
        std::int32_t  increment;
        std::uint32_t fresh; ///< no frame has run since a reset
        std::uint32_t dirty; ///< the frames from here whose sample an edge or a turn has reached
    };

    explicit constexpr oscillator4(const design_type& d) noexcept
    : m_rows(detail::rows_of<S>(d.form, d.amplitude, d.width))
    , m_increment(detail::increment_of_design(d.frequency))
    , m_start(catenae::detail::tone_phase(d.phase))
    , m_design(d) {}

    constexpr design_type design() const noexcept {
        return m_design;
    }

    constexpr void set_design(const design_type& d) noexcept {
        *this = oscillator4(d);
    }

    void reset(state& st) const noexcept {
        st.phase     = m_start;
        st.held      = S(0);
        st.p0        = S(0);
        st.p1        = S(0);
        st.increment = m_increment;
        st.fresh     = 1;
        st.dirty     = 0;
    }

    template <control C = Control, std::enable_if_t<C == control::none, int> = 0>
    void generate(state& st, catenae::span<S> out) const noexcept {
        run(st, out.data(), out.size() / Ch, nullptr);
    }

    template <control C = Control, std::enable_if_t<C == control::frequency, int> = 0>
    void generate(state& st, catenae::span<S> out, catenae::span<const S> frequency) const noexcept {
        run(st, out.data(), out.size() / Ch, frequency.data());
    }

  private:
    /// What four samples gain from one edge.
    struct four {
        S before, at, next, after;
    };

    /// The cubic B-spline's step and ramp, less the plain ones, at the four samples about an edge a
    /// fraction d before sample n + 1 (e = 1 - d after sample n).
    static four spread(four q, S d, S h, S turn) noexcept {
        const S e  = S(1) - d;
        const S d2 = d * d, e2 = e * e;
        const S d4 = d2 * d2, e4 = e2 * e2;
        // the step: s(tau) - step(tau)
        q.before += h * (d4 * S(1.0 / 24.0));
        q.at += h * (S(0.5) - e * S(2.0 / 3.0) + e2 * e * S(1.0 / 3.0) - e4 * S(0.125));
        q.next += h * (S(-0.5) + d * S(2.0 / 3.0) - d2 * d * S(1.0 / 3.0) + d4 * S(0.125));
        q.after += h * (e4 * S(-1.0 / 24.0));
        // the ramp: R(tau) - max(tau, 0), which is even
        q.before += turn * (d4 * d * S(1.0 / 120.0));
        q.at += turn * (S(7.0 / 30.0) - e * S(0.5) + e2 * S(1.0 / 3.0) - e4 * S(1.0 / 12.0) + e4 * e * S(0.025));
        q.next += turn * (S(7.0 / 30.0) - d * S(0.5) + d2 * S(1.0 / 3.0) - d4 * S(1.0 / 12.0) + d4 * d * S(0.025));
        q.after += turn * (e4 * e * S(1.0 / 120.0));
        return q;
    }

    [[gnu::noinline]] static four edges(const detail::rows<S>& r, std::uint32_t u, std::int32_t delta, four q) noexcept {
        constexpr std::int64_t one = 4294967296;
        const std::int64_t     w   = r.two ? static_cast<std::int64_t>(r.width) : one;
        const S                mag = static_cast<S>(detail::magnitude(delta));
        const S                f   = mag * detail::k_scale<S>;
        const std::int64_t     end = static_cast<std::int64_t>(u) + delta;
        if (delta > 0) {
            if (r.two && u < w && w <= end) {
                q = spread(q, detail::count<S>(end - w) / mag, r.h1, r.d1 * f);
            }
            if (one <= end) {
                q = spread(q, detail::count<S>(end - one) / mag, r.h0, r.d0 * f);
            }
            if (r.two && one + w <= end) {
                q = spread(q, detail::count<S>(end - one - w) / mag, r.h1, r.d1 * f);
            }
        }
        else if (delta < 0) {
            if (r.two && end < w && w <= u) {
                q = spread(q, detail::count<S>(w - end) / mag, -r.h1, r.d1 * f);
            }
            if (end < 0) {
                q = spread(q, detail::count<S>(-end) / mag, -r.h0, r.d0 * f);
            }
            if (r.two && end < w - one) {
                q = spread(q, detail::count<S>(w - one - end) / mag, -r.h1, r.d1 * f);
            }
        }
        return q;
    }

    // A frame whose sample no edge and no turn has reached writes the sample before's own value.
    void run(state& st, S* out, std::size_t frames, const S* fc) const noexcept {
        const std::uint32_t width = m_rows.width;
        const S             a0 = m_rows.a0, s0 = m_rows.s0, a1 = m_rows.a1, s1 = m_rows.s1;
        const S             amplitude = m_design.amplitude;
        std::uint32_t       u         = st.phase;
        S                   held = st.held, p0 = st.p0, p1 = st.p1;
        std::uint32_t       dirty    = st.dirty;
        std::int32_t        inc      = k_frequency ? st.increment : m_increment;
        std::int32_t        inc_prev = st.increment;
        bool                below    = u < width;
        if constexpr (k_frequency) {
            if (st.fresh != 0u && fc != nullptr && frames != 0) {
                inc_prev = detail::increment_of(fc[0]);
            }
        }
        for (std::size_t n = 0; n < frames; ++n) {
            const S naive = below ? a0 + s0 * (static_cast<S>(u) * detail::k_scale<S>)
                                  : a1 + s1 * (static_cast<S>(u - width) * detail::k_scale<S>);
            four    q{held, p0, p1, S(0)};
            if constexpr (k_frequency) {
                if (fc != nullptr) {
                    inc = detail::increment_of(fc[n]);
                }
                if (inc != inc_prev) { // a turn exactly on sample n: 1/120, 7/30, 1/120 of it
                    const S moved = static_cast<S>(inc) - static_cast<S>(inc_prev);
                    const S turn  = (below ? s0 : s1) * (moved * detail::k_scale<S>);
                    q.before += turn * S(1.0 / 120.0);
                    q.at += turn * S(7.0 / 30.0);
                    q.next += turn * S(1.0 / 120.0);
                    inc_prev = inc;
                    dirty    = dirty > 3u ? dirty : 3u;
                }
            }
            const std::uint32_t next       = u + static_cast<std::uint32_t>(inc);
            const bool          below_next = next < width;
            if (((next < u) != (inc < 0)) || below_next != below) {
                q     = edges(m_rows, u, inc, q);
                dirty = 4u;
            }
            u     = next;
            below = below_next;
            S y   = q.before;
            if (dirty != 0u) {
                held = naive + q.at;
                p0   = q.next;
                p1   = q.after;
                y    = y > amplitude ? amplitude : (y < -amplitude ? -amplitude : y);
                --dirty;
            }
            else {
                held = naive;
            }
            for (std::size_t c = 0; c < Ch; ++c) {
                out[n * Ch + c] = y;
            }
        }
        st.phase     = u;
        st.held      = held;
        st.p0        = p0;
        st.p1        = p1;
        st.increment = inc;
        st.fresh     = frames != 0 ? 0u : st.fresh;
        st.dirty     = dirty;
    }

    detail::rows<S> m_rows;
    std::int32_t    m_increment;
    std::uint32_t   m_start;
    design_type     m_design;
};


/// A phase as a signal: frame n is the phase after frame n's increment, in half-cycles on
/// [-1, 1), the word's top 24 bits in float so that it is never 1 (the design's 4.7).
template <typename S, control Control = control::none>
class phasor {
    static_assert(!takes(Control, control::sync), "a phasor takes a frequency or nothing");
    static constexpr bool k_frequency = takes(Control, control::frequency);

  public:
    using output_port = catenae::port<S, 1>; // control_port_for<S, unit::phase> in the design
    using value_type  = S;

    struct state {
        std::uint32_t phase;
        std::int32_t  increment;
    };

    constexpr phasor(double frequency, double phase = 0.0) noexcept
    : m_increment(detail::increment_of_design(frequency))
    , m_start(catenae::detail::tone_phase(phase)) {}

    void reset(state& st) const noexcept {
        st.phase     = m_start;
        st.increment = m_increment;
    }

    template <control C = Control, std::enable_if_t<C == control::none, int> = 0>
    void generate(state& st, catenae::span<S> out) const noexcept {
        run(st, out, nullptr);
    }

    template <control C = Control, std::enable_if_t<C == control::frequency, int> = 0>
    void generate(state& st, catenae::span<S> out, catenae::span<const S> frequency) const noexcept {
        run(st, out, frequency.data());
    }

    /// A phase word as the control's value.
    static S as_control(std::uint32_t u) noexcept {
        if constexpr (std::is_same<S, float>::value) {
            return static_cast<S>(static_cast<std::int32_t>(u & 0xFFFFFF00u)) * S(1.0 / 2147483648.0);
        }
        else {
            return static_cast<S>(static_cast<std::int32_t>(u)) * S(1.0 / 2147483648.0);
        }
    }

  private:
    void run(state& st, catenae::span<S> out, const S* fc) const noexcept {
        std::uint32_t u   = st.phase;
        std::int32_t  inc = k_frequency ? st.increment : m_increment;
        for (std::size_t n = 0; n < out.size(); ++n) {
            if constexpr (k_frequency) {
                if (fc != nullptr) {
                    inc = detail::increment_of(fc[n]);
                }
            }
            u += static_cast<std::uint32_t>(inc);
            out[n] = as_control(u);
        }
        st.phase     = u;
        st.increment = inc;
    }

    std::int32_t  m_increment;
    std::uint32_t m_start;
};


} // namespace sketch


// The free oscillators are generators as the contract stands today, so an emit takes one.
template <typename S, std::size_t Ch, sketch::carries Carries>
struct catenae::is_generator<sketch::oscillator<S, Ch, sketch::control::none, Carries>> : std::true_type {};

#endif // CATENAE_SKETCH_OSCILLATOR_SKETCH_H
