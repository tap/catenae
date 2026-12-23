/// @file glide.h
/// @brief A read point's glide, which `feedback_delay` and `multitap` share: the point as a signed
/// Q32.32 word, its step toward a goal, and the designer of the step's words.
//
// Copyright 2026 Timothy Place
//
// The glide is a critically damped second-order step on the read point P and its speed v,
// P' = P + v, v' = (1 - 2a) v - a^2 (P - T), a double pole at 1 - a, a = 1 - exp(-6.6384 / G) for a
// glide of G frames (docs/design/feedback_delay.md section 4). P is a signed Q32.32 word, each step
// into it rounded away from zero and held to the word, [-2^31, 2^31) frames; a glide ends on the
// frame where its error and its speed are both under 2^-20 frames. In float and double the words
// are 1 - 2a and a^2, rounded so the poles stay real; in fixed point a is one mantissa and its
// shift, and v a signed word of 32 + sigma bits of fraction, sigma from G
// (docs/design/feedback_delay.md 8.2.5); there a speed of 0 that would stay 0 short of the goal is
// made one unit toward it, so the point crawls to its goal, 2^-32 frames a frame, and no glide
// stands short of it. The designers are compiled, in `src/glide_design.cpp`. Each stage keeps its
// own point, goal, speed and flag, and calls the step with them.

#ifndef CATENAE_DETAIL_GLIDE_H
#define CATENAE_DETAIL_GLIDE_H

#include "catenae/compiler.h"
#include "catenae/line.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// Whether a glide is in fixed point: its words one mantissa, its speed a scaled word.
    template <typename S>
    inline constexpr bool k_glide_fixed = format_traits<S>::is_fixed_point;

    /// A glide's two words in float and double: its decay, 1 - 2a, and its pull, a^2, rounded so
    /// the poles stay real.
    template <typename S>
    struct glide_words {
        S decay; ///< 1 - 2a
        S pull;  ///< a^2, at most (1 - decay)^2 / 4
    };

    /// A glide's one word in fixed point: a = mantissa 2^-shift, the mantissa in [2^31, 2^32), and
    /// the speed's fraction, 32 + sigma bits.
    struct glide_fixed_words {
        std::uint32_t mantissa; ///< a's 32 bits, 0 for a glide of 0
        std::int32_t  shift;    ///< a = mantissa 2^-shift, at least 32
        std::int32_t  sigma;    ///< floor(log2 glide_frames) - 4
    };

    /// A glide's words: the decay and the pull in float and double, else the one word.
    template <typename S>
    using glide_t = std::conditional_t<k_glide_fixed<S>, glide_fixed_words, glide_words<S>>;

    /// A glide's speed: the format, or a signed word whose fraction the glide's sigma states.
    template <typename S>
    using glide_speed_t = std::conditional_t<k_glide_fixed<S>, std::int64_t, S>;

    /// The floating format a glide's speed and error are carried in: the format, or `float` where
    /// it is a fixed-point tag, which no fixed path reads.
    template <typename S>
    using glide_real_t = std::conditional_t<k_glide_fixed<S>, float, S>;

    /// The glide of `glide_frames` in `float` or `double`, its exponential the format's: a = 1 -
    /// exp(-6.6384 / `glide_frames`), the decay rounded once and the pull rounded toward zero until
    /// (1 - decay)^2 - 4 pull, taken exactly, is not negative; zeros for 0, which jumps.
    glide_words<float>  glide_of(std::uint32_t glide_frames, float) noexcept;
    glide_words<double> glide_of(std::uint32_t glide_frames, double) noexcept;

    /// The glide of `glide_frames` in integers: a = 1 - exp(-w t / `glide_frames`), w t the root of
    /// (1 + y) e^(-y) = 0.01, rounded half up to its mantissa; zeros for 0, which jumps.
    glide_fixed_words glide_fixed(std::uint32_t glide_frames) noexcept;

    /// The glide of `glide_frames` in the format's words.
    template <typename S>
    glide_t<S> glide_for(std::uint32_t glide_frames) noexcept {
        if constexpr (k_glide_fixed<S>) {
            return glide_fixed(glide_frames);
        }
        else {
            return glide_of(glide_frames, S{});
        }
    }

    /// The most a fixed-point speed holds, taken to a wider scale or stepped: 2^61, so twice it and a
    /// pull stay in the word.
    inline constexpr std::uint64_t k_glide_most_speed = std::uint64_t{1} << 61u;

    /// A speed of 32 + `from` bits of fraction at 32 + `to`: its word times 2^(to - from), rounded
    /// toward zero where the scale narrows and held to 2^61 in magnitude where it widens.
    constexpr std::int64_t glide_speed_at(std::int64_t v, std::int32_t from, std::int32_t to) noexcept {
        const std::uint64_t mag =
            v < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v);
        std::uint64_t out = 0;
        if (to >= from) {
            const auto bits = static_cast<unsigned>(to - from);
            out             = mag > (k_glide_most_speed >> bits) ? k_glide_most_speed : mag << bits;
        }
        else {
            out = mag >> static_cast<unsigned>(from - to);
        }
        return v < 0 ? -static_cast<std::int64_t>(out) : static_cast<std::int64_t>(out);
    }

    /// 2^32, 2^-32, a glide's end, 2^-20 frames, and the fastest speed, 2^31 frames a frame.
    template <typename R>
    inline constexpr R k_glide_two_32 = R(4294967296.0);

    template <typename R>
    inline constexpr R k_glide_two_m32 = R(1.0 / 4294967296.0);

    template <typename R>
    inline constexpr R k_glide_end = R(1.0 / 1048576.0);

    template <typename R>
    inline constexpr R k_glide_fastest = R(2147483648.0);

    /// 2^-20 frames in Q32.32.
    inline constexpr std::int64_t k_glide_end_q = 4096;

    /// A time as Q32.32: its fraction, of the format, times 2^32 is exact and below 2^32.
    template <typename S>
    std::int64_t glide_point_of(std::uint32_t frames, delay_fraction_t<S> fraction) noexcept {
        if constexpr (k_glide_fixed<S>) {
            return static_cast<std::int64_t>((std::uint64_t{frames} << 32u) | fraction);
        }
        else {
            const auto q = static_cast<std::uint32_t>(fraction * k_glide_two_32<S>);
            return static_cast<std::int64_t>((std::uint64_t{frames} << 32u) | q);
        }
    }

    /// A point's fraction, its low 32 bits.
    CATENAE_ALWAYS_INLINE constexpr std::uint32_t glide_low(std::int64_t p) noexcept {
        return static_cast<std::uint32_t>(static_cast<std::uint64_t>(p) & 0xFFFFFFFFu);
    }

    /// A two's complement word as the signed value it spells.
    constexpr std::int64_t glide_signed_of(std::uint64_t u) noexcept {
        return u <= std::uint64_t{0x7FFFFFFFFFFFFFFFu} ? static_cast<std::int64_t>(u)
                                                       : -static_cast<std::int64_t>(~u) - 1;
    }

    /// `p` moved by `size`, down or up, and held to its word: [-2^31, 2^31) frames.
    CATENAE_ALWAYS_INLINE constexpr std::int64_t glide_moved(std::int64_t p, std::uint64_t size, bool down) noexcept {
        constexpr std::uint64_t top  = std::uint64_t{0x7FFFFFFFFFFFFFFFu};
        const auto              u    = static_cast<std::uint64_t>(p);
        const std::uint64_t     room = down ? u + (top + 1u) : top - u; // the frames to the word's end
        const std::uint64_t     by   = size < room ? size : room;
        return glide_signed_of(down ? u - by : u + by);
    }

    /// One step of the glide from its error `e`: the position by the speed, as Q32.32 rounded away
    /// from zero and held to its word, then the speed; the end where both are under 2^-20 frames,
    /// which puts the point on its goal.
    template <typename R>
    CATENAE_ALWAYS_INLINE void glide_step(std::int64_t& position, R& speed, std::uint32_t& gliding, std::int64_t goal,
                                          R e, R decay, R pull) noexcept {
        const R    v             = speed;
        const bool down          = v < R{0};
        R          m             = down ? -v : v;
        m                        = m < k_glide_fastest<R> ? m : k_glide_fastest<R>;
        const auto          k    = static_cast<std::uint32_t>(m);
        const R             s    = (m - static_cast<R>(k)) * k_glide_two_32<R>; // exact: m - k, and a power of two
        const auto          u    = static_cast<std::uint32_t>(s);
        const std::uint64_t size = (std::uint64_t{k} << 32u) + u + (static_cast<R>(u) < s ? 1u : 0u);
        position                 = glide_moved(position, size, down);
        speed                    = (decay * v) - (pull * e);
        if (e < k_glide_end<R> && e > -k_glide_end<R> && v < k_glide_end<R> && v > -k_glide_end<R>) {
            position = goal;
            speed    = R{0};
            gliding  = 0u;
        }
    }

    /// `m x / 2^bits` rounded half up, `bits` at least 32: the 96-bit product split at 32 bits.
    CATENAE_ALWAYS_INLINE std::int64_t glide_times_a(std::uint32_t m, std::int64_t x, int bits) noexcept {
        const std::int64_t  hi  = shift_right(x, 32);
        const std::uint64_t lo  = (static_cast<std::uint64_t>(x) & 0xFFFFFFFFu) * m;
        const std::int64_t  top = (hi * std::int64_t{m}) + static_cast<std::int64_t>(lo >> 32u); // m x / 2^32, floored
        if (bits == 32) {
            return top + ((lo & 0x80000000u) != 0u ? 1 : 0);
        }
        return shift_right<std::int64_t>(top + shift_left<std::int64_t>(1, bits - 33), bits - 32);
    }

    /// A point's error from its goal, in Q32.32 and held to its word. A goal is a time and never
    /// negative, so the difference leaves the word only downward: a point more than 2^31 frames
    /// under its goal has the word's least.
    CATENAE_ALWAYS_INLINE constexpr std::int64_t glide_error(std::int64_t position, std::int64_t goal) noexcept {
        check_audit(goal >= 0, check::invariant);
        const std::int64_t floor = std::numeric_limits<std::int64_t>::min() + goal;
        return (position < floor ? floor : position) - goal;
    }

    /// One step of the glide in integers from its error `e` in Q32.32, which `glide_error` gives:
    /// the position by the speed, rounded away from zero and held to its word, then v' = v - a (2 v
    /// + a e), each product of a rounded half up, held to 2^61 in magnitude; the end where both are
    /// under 2^-20 frames, which puts the point on its goal. With a speed of at most 2^61 and an
    /// error inside the word no sum here leaves int64: a 2^sigma is under 0.415, so |2 v + a e| is
    /// under 2^62 + 0.415 2^63, and a is under 1. A speed of 0 that would stay 0 short of the goal,
    /// which every later frame would find again, is made one unit toward it: the point then crawls
    /// there, 2^-32 frames a frame, and the glide ends.
    CATENAE_ALWAYS_INLINE void glide_step_fixed(std::int64_t& position, std::int64_t& speed, std::uint32_t& gliding,
                                                std::int64_t goal, std::int64_t e,
                                                const glide_fixed_words& g) noexcept {
        const std::int64_t  v     = speed;
        const int           sigma = g.sigma;
        const std::uint64_t mag =
            v < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v);
        std::uint64_t size = 0;
        if (sigma >= 0) {
            const auto bits = static_cast<unsigned>(sigma);
            size            = (mag + ((std::uint64_t{1} << bits) - 1u)) >> bits;
        }
        else {
            const auto          bits = static_cast<unsigned>(-sigma);
            const std::uint64_t most = (std::uint64_t{1} << (63u - bits)) - 1u; // under 2^31 frames a frame
            size                     = (mag < most ? mag : most) << bits;
        }
        position = glide_moved(position, size, v < 0);
        const bool ended =
            e < k_glide_end_q && e > -k_glide_end_q && mag < (std::uint64_t{1} << static_cast<unsigned>(12 + sigma));
        const std::int64_t w    = glide_times_a(g.mantissa, e, g.shift - sigma);
        const std::int64_t next = v - glide_times_a(g.mantissa, (2 * v) + w, g.shift);
        constexpr auto     most = static_cast<std::int64_t>(k_glide_most_speed);
        const std::int64_t held = next > most ? most : (next < -most ? -most : next);
        // At rest short of the goal, and staying so, every later frame would be this one: it crawls.
        speed = (v == 0 && held == 0) ? (e > 0 ? -1 : 1) : held;
        if (ended) {
            position = goal;
            speed    = 0;
            gliding  = 0u;
        }
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_GLIDE_H
