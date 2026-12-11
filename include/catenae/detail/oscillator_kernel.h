/// @file oscillator_kernel.h
/// @brief What `oscillator` and `phasor` share: their controls' conversions, a shape's two
/// segments, and the two-point kernel that band-limits an edge.
//
// Copyright 2026 Timothy Place
//
// The phase is a 32-bit word, 2^32 to a cycle, and an increment a signed word, so a frequency
// below 0 runs the phase backwards. A frequency control, a fraction of Nyquist, is its increment
// times 2^-31; a phase control, half-cycles on [-1, 1), is the accumulator's word times 2^-31.
// Past the phase the arithmetic is in the sample's type.
//
// The kernel is a shape convolved with a triangle two frames wide (V. Valimaki and A.
// Huovilainen, "Antialiasing oscillators in subtractive synthesis", IEEE Signal Processing
// Magazine 24(2), 2007, for the step; F. Esqueda, V. Valimaki and S. Bilbao, "Aliasing reduction
// in soft-clipping algorithms", Proc. EUSIPCO 2015, Table 1, for the ramp): an edge a fraction d
// of a frame before sample n + 1, a step h and a turn of the slope s a frame, adds
// h d^2 / 2 + s d^3 / 6 to sample n and -h (1 - d)^2 / 2 + s (1 - d)^3 / 6 to sample n + 1.

#ifndef CATENAE_DETAIL_OSCILLATOR_KERNEL_H
#define CATENAE_DETAIL_OSCILLATOR_KERNEL_H

#include <cstdint>
#include <cstring>
#include <type_traits>

#include "catenae/namespace.h"
#include "catenae/sanitize.h"
#include "catenae/tone.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// 2^32, a cycle of the phase.
    inline constexpr double k_oscillator_cycle = 4294967296.0;

    /// 2^-32 in a format: a phase word as a fraction of a cycle.
    template <typename S>
    inline constexpr S k_oscillator_scale = static_cast<S>(1.0 / 4294967296.0);

    /// 1/6 in a format: a turn's share of a sample on an edge.
    template <typename S>
    inline constexpr S k_oscillator_sixth = static_cast<S>(1.0 / 6.0);

    /// 2 pi in a format: a sine's slope a cycle.
    template <typename S>
    inline constexpr S k_oscillator_two_pi = static_cast<S>(6.283185307179586476925286766559);

    /// A design's frequency, in cycles per sample, as an increment: `tone`'s own conversion, modulo
    /// 1, to the nearest word with a tie rounded up, and 0 where it is not finite or is 1e9 or
    /// more; the word read as signed, so a frequency past a half runs backwards.
    constexpr std::int32_t oscillator_design_increment(double cycles) noexcept {
        return static_cast<std::int32_t>(tone_phase(cycles));
    }

    /// An increment as the value of a frequency control in a format: exact in `double`, the
    /// nearest of 24 bits in `float`, the conversion rounding and the scale exact.
    template <typename S>
    constexpr S oscillator_control_of(std::int32_t increment) noexcept {
        return static_cast<S>(increment) * static_cast<S>(1.0 / 2147483648.0);
    }

    /// Where a frequency control rests: the increment that the value `oscillator_control_of`
    /// gives converts to, as `oscillator_increment` converts a finite value, in a constant
    /// expression where the design is one.
    template <typename S>
    constexpr std::int32_t oscillator_rest(std::int32_t increment) noexcept {
        const S c = oscillator_control_of<S>(increment);
        if (c >= S(1)) {
            return 0x7FFFFFFF;
        }
        if (c <= S(-1)) {
            return -0x7FFFFFFF - 1;
        }
        return static_cast<std::int32_t>(c * static_cast<S>(2147483648.0));
    }

    /// A value's bits, and whether its magnitude is below 1, is not a number, or is negative.
    template <typename S>
    struct oscillator_bits {
        using fields = ieee_fields<S>;
        using bits   = typename fields::bits;

        static constexpr bits k_one =
            static_cast<bits>(std::is_same<S, float>::value ? 0x3F800000ull : 0x3FF0000000000000ull);
        static constexpr bits k_sign = fields::k_magnitude + 1u;

        bits value;

        explicit oscillator_bits(S x) noexcept {
            std::memcpy(&value, &x, sizeof value); // a bit cast (DEV-006)
        }

        bool below_one() const noexcept {
            return (value & fields::k_magnitude) < k_one;
        }

        bool not_a_number() const noexcept {
            return (value & fields::k_magnitude) > fields::k_exponent;
        }

        bool not_finite() const noexcept {
            return (value & fields::k_magnitude) >= fields::k_exponent;
        }

        bool negative() const noexcept {
            return (value & k_sign) != 0u;
        }
    };

    /// A frequency control at or past either end of its range, or not a number: 2^31 - 1 at and
    /// above 1, -2^31 at and below -1, and 0 for what is not a number, told by its bits.
    template <typename S>
    std::int32_t oscillator_increment_wild(oscillator_bits<S> b) noexcept {
        if (b.not_a_number()) {
            return 0;
        }
        return b.negative() ? -0x7FFFFFFF - 1 : 0x7FFFFFFF;
    }

    /// A frequency control, a fraction of Nyquist, as an increment: c times 2^31 with its fraction
    /// dropped, toward zero.
    template <typename S>
    std::int32_t oscillator_increment(S c) noexcept {
        const oscillator_bits<S> b(c);
        if (b.below_one()) {
            return static_cast<std::int32_t>(c * static_cast<S>(2147483648.0));
        }
        return oscillator_increment_wild(b);
    }

    /// A phase control out of [-1, 1): wrapped into it with no maths library, -1 where it is not
    /// finite, and 0 past the last odd integer the format holds, every value there being even.
    template <typename S>
    std::int32_t oscillator_phase_wild(S c, oscillator_bits<S> b) noexcept {
        constexpr S even = std::is_same<S, float>::value ? S(16777216.0) : S(9007199254740992.0);
        if (b.not_finite()) {
            return -0x7FFFFFFF - 1;
        }
        if (!(c > -even && c < even)) {
            return 0;
        }
        const S t     = (c + S(1)) * S(0.5);
        const S whole = std::is_same<S, float>::value ? static_cast<S>(static_cast<std::int32_t>(t))
                                                      : static_cast<S>(static_cast<std::int64_t>(t));
        const S floor = whole > t ? whole - S(1) : whole;
        const S w     = c - S(2) * floor; // on [-1, 1], 1 only by rounding
        return w >= S(1) || w < S(-1) ? -0x7FFFFFFF - 1 : static_cast<std::int32_t>(w * static_cast<S>(2147483648.0));
    }

    /// A phase control, half-cycles on [-1, 1), as the accumulator's signed word: times 2^31,
    /// its fraction dropped toward zero.
    template <typename S>
    std::int32_t oscillator_phase(S c) noexcept {
        const oscillator_bits<S> b(c);
        if (b.below_one()) {
            return static_cast<std::int32_t>(c * static_cast<S>(2147483648.0));
        }
        return oscillator_phase_wild(c, b);
    }

    /// An increment's magnitude.
    constexpr std::uint32_t oscillator_magnitude(std::int32_t x) noexcept {
        return x < 0 ? 0u - static_cast<std::uint32_t>(x) : static_cast<std::uint32_t>(x);
    }

    /// A count of phase from 0 to 2^32 - 1, in S: through an unsigned word, which a 32-bit
    /// target with a floating-point unit converts in an instruction.
    template <typename S>
    constexpr S oscillator_count(std::int64_t x) noexcept {
        return static_cast<S>(static_cast<std::uint32_t>(x));
    }

    /// Two straight segments over a cycle, times the amplitude, and their two edges: the value is
    /// a0 + s0 p before the width and a1 + s1 (p - width) from it, p a fraction of a cycle.
    template <typename S>
    struct oscillator_rows {
        S             a0, s0, a1, s1; ///< the two segments
        S             h0, d0, h1, d1; ///< forwards through 0 and through the width: the step, the turn a cycle
        std::uint32_t width;          ///< where the second begins; all ones for a saw, which has none
        bool          two;            ///< whether there is a second
    };

    /// A pulse's width as a word, held one word inside either end; the lowest where it is not a
    /// number.
    constexpr std::uint32_t oscillator_width_word(double width) noexcept {
        constexpr double least = 1.0 / k_oscillator_cycle;
        const double     held  = !(width > least) ? least : (width > 1.0 - least ? 1.0 - least : width);
        return static_cast<std::uint32_t>(static_cast<std::uint64_t>(held * k_oscillator_cycle + 0.5));
    }

    /// The rows of a saw (`kind` 0), a pulse of width `width` (1) or a triangle (2).
    template <typename S>
    constexpr oscillator_rows<S> oscillator_rows_of(unsigned kind, S amplitude, std::uint32_t width) noexcept {
        double        w = 1.0, a0 = -1.0, s0 = 2.0, a1 = 1.0, s1 = 2.0;
        std::uint32_t word = 0xFFFFFFFFu;
        bool          two  = false;
        if (kind == 1u) {
            word = width;
            w    = static_cast<double>(word) / k_oscillator_cycle;
            a0   = 1.0;
            s0   = 0.0;
            a1   = -1.0;
            s1   = 0.0;
            two  = true;
        }
        else if (kind == 2u) {
            word = 0x80000000u;
            w    = 0.5;
            a0   = -1.0;
            s0   = 4.0;
            a1   = 1.0;
            s1   = -4.0;
            two  = true;
        }
        const double       h0 = a0 - (a1 + s1 * (1.0 - w));
        const double       d0 = s0 - s1;
        const double       h1 = a1 - (a0 + s0 * w);
        const double       d1 = s1 - s0;
        oscillator_rows<S> r{static_cast<S>(a0) * amplitude,
                             static_cast<S>(s0) * amplitude,
                             static_cast<S>(a1) * amplitude,
                             static_cast<S>(s1) * amplitude,
                             static_cast<S>(h0) * amplitude,
                             static_cast<S>(d0) * amplitude,
                             static_cast<S>(h1) * amplitude,
                             static_cast<S>(d1) * amplitude,
                             word,
                             two};
        if (!two) { // a saw's last phase word reads the second segment: the first's value there
            r.a1 = r.a0 + r.s0 * (static_cast<S>(word) * k_oscillator_scale<S>);
        }
        return r;
    }

    /// Whether a value is not zero, either sign of zero being zero: what the frame before left
    /// for this one, told without an equality of floating point.
    template <typename S>
    constexpr bool oscillator_nonzero(S x) noexcept {
        return x < S(0) || x > S(0);
    }

    /// A frame's sample and what it leaves for the next.
    template <typename S>
    struct oscillator_pair {
        S now;
        S next;
    };

    /// An edge a fraction d of a frame before the next sample: a step h and a turn of the slope
    /// a frame, on the two samples either side.
    template <typename S>
    inline oscillator_pair<S> oscillator_correct(oscillator_pair<S> p, S d, S h, S turn) noexcept {
        const S rest = S(1) - d;
        p.now += h * d * d * S(0.5) + turn * d * d * d * k_oscillator_sixth<S>;
        p.next += -h * rest * rest * S(0.5) + turn * rest * rest * rest * k_oscillator_sixth<S>;
        return p;
    }

    /// A fraction of a frame, held to 1. In a restarted frame the move before the restart is the
    /// increment less the part after it, which is rounded toward zero, so the move can be a word
    /// longer than its share: an edge it passes is at the frame's start at the earliest.
    template <typename S>
    constexpr S oscillator_at_most_one(S d) noexcept {
        return d > S(1) ? S(1) : d;
    }

    /// The edges a move of `delta` from phase u passes, each corrected: `increment` is the whole
    /// frame's, and `after` the part of the frame that follows this move.
    template <typename S>
    oscillator_pair<S> oscillator_edges(const oscillator_rows<S>& r, std::uint32_t u, std::int32_t delta, S after,
                                        std::int32_t increment, oscillator_pair<S> p) noexcept {
        constexpr std::int64_t one = 4294967296;
        const std::int64_t     w   = r.two ? static_cast<std::int64_t>(r.width) : one;
        const S                mag = static_cast<S>(oscillator_magnitude(increment));
        const S                f   = mag * k_oscillator_scale<S>;
        const std::int64_t     end = static_cast<std::int64_t>(u) + delta;
        if (delta > 0) {
            if (r.two && u < w && w <= end) {
                p = oscillator_correct(p, oscillator_at_most_one(after + oscillator_count<S>(end - w) / mag), r.h1,
                                       r.d1 * f);
            }
            if (one <= end) {
                p = oscillator_correct(p, oscillator_at_most_one(after + oscillator_count<S>(end - one) / mag), r.h0,
                                       r.d0 * f);
            }
            if (r.two && one + w <= end) {
                p = oscillator_correct(p, oscillator_at_most_one(after + oscillator_count<S>(end - one - w) / mag),
                                       r.h1, r.d1 * f);
            }
        }
        else if (delta < 0) {
            if (r.two && end < w && w <= u) {
                p = oscillator_correct(p, oscillator_at_most_one(after + oscillator_count<S>(w - end) / mag), -r.h1,
                                       r.d1 * f);
            }
            if (end < 0) {
                p = oscillator_correct(p, oscillator_at_most_one(after + oscillator_count<S>(-end) / mag), -r.h0,
                                       r.d0 * f);
            }
            if (r.two && end < w - one) {
                p = oscillator_correct(p, oscillator_at_most_one(after + oscillator_count<S>(w - one - end) / mag),
                                       -r.h1, r.d1 * f);
            }
        }
        return p;
    }

    /// The frames from phase u that pass no edge, at a constant increment: to the width or the
    /// wrap ahead of the phase, whichever it meets first. `below` is whether u is before the
    /// width, which a saw always is; `two` whether the shape has a second segment.
    constexpr std::uint32_t oscillator_clear_frames(std::uint32_t u, bool below, bool two, std::uint32_t width,
                                                    std::int32_t increment) noexcept {
        if (increment > 0) {
            const std::uint32_t room = two && below ? width - u - 1u : 0xFFFFFFFFu - u;
            return room / static_cast<std::uint32_t>(increment);
        }
        if (increment < 0) {
            const std::uint32_t room = two && !below ? u - width : u;
            return room / oscillator_magnitude(increment);
        }
        return 0xFFFFFFFFu;
    }

    /// Whether a sync source's phase rose through 0 the short way between two frames' words.
    constexpr bool oscillator_rose(std::int32_t before, std::int32_t now) noexcept {
        const auto step =
            static_cast<std::int32_t>(static_cast<std::uint32_t>(now) - static_cast<std::uint32_t>(before));
        return before < 0 && now >= 0 && step > 0;
    }

    /// The fraction of a frame that follows a sync source's rise through 0.
    template <typename S>
    S oscillator_rise_fraction(std::int32_t before, std::int32_t now) noexcept {
        const auto step =
            static_cast<std::int32_t>(static_cast<std::uint32_t>(now) - static_cast<std::uint32_t>(before));
        return static_cast<S>(now) / static_cast<S>(step);
    }

    /// The part of a restarted frame's increment that follows the restart, a fraction `d` of it,
    /// rounded toward zero and never more than the increment: in `float` the fraction can round to
    /// 1 and the increment's magnitude up.
    template <typename S>
    std::int32_t oscillator_after_restart(S d, std::int32_t increment) noexcept {
        const std::uint32_t whole = oscillator_magnitude(increment);
        const auto          made  = static_cast<std::uint32_t>(d * static_cast<S>(whole));
        const std::uint32_t part  = made > whole ? whole : made;
        return static_cast<std::int32_t>(increment >= 0 ? part : 0u - part);
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_OSCILLATOR_KERNEL_H
