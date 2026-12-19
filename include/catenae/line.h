/// @file line.h
/// @brief `line<S, Ch>`: frames kept in storage the caller supplies, the newest written over the
/// oldest, and the reads of them at a time counted back from a frame the stage names.
///
/// A line is a backing's frames in a circle, where the next is written, and the reads of it. A
/// stage that keeps one declares its backing as any stage does, holds a `line<S, Ch>` in its state
/// and binds it in its reset; `delay_line` and `feedback_delay` are two such stages. It is an
/// aggregate of a pointer and two 32-bit words, 12 bytes where a pointer is 32 bits and 16 where
/// it is 64, and all zeros it views nothing, a state not yet reset. A read is a
/// `delay_line_read<S, Read>`, whole frames, a fraction and the weights, oldest frame first, from
/// `delay_weights` or the stage's own; it takes `delay_read_points<Read>` frames, from
/// `from - frames - delay_read_before<Read>` to `from - frames + delay_read_after<Read>`, its time
/// counted back from a frame `from` the stage names. Let h be the frames `from` stands after the
/// newest frame held, 0 for the frame `push` returned, 1 for `write`: the read is of frames the
/// line holds when `frames` is at least `line_least_frames<Read>(h)` and at most
/// `line_most_frames<Read>(length, h)`, and its arithmetic stays in the backing when
/// `frames + delay_read_before<Read> <= length`. The sum is exact, in the format in `float` and
/// `double` and in an `int64` in Q1.30 of the value in fixed point, rounded once, half up, and
/// saturated. A read counted forward from frame p at a fraction g in (0, 1) is the read at 0
/// frames and 1 - g counted back from the frame after p.
///
/// At the audit level each member checks what it indexes; at the boundary level none does, and
/// a stage holds its times to the two ends where they enter. A read across the write point of a
/// line not written in step, or of `length - delay_read_before<Read>` frames from the frame just
/// pushed, is inside the memory and no check sees it. Weights a stage makes itself whose sizes
/// sum past 4 in Q1.30 overflow the fixed-point sum. A copy of a line views the same frames.
/// A kernel may read through a local copy of the line and store `write` back.
///
/// | Contract   |                                                                                       |
/// |------------|---------------------------------------------------------------------------------------|
/// | Layout     | `values`, `length`, `write`; 12 or 16 bytes; all zeros views nothing                  |
/// | Backing    | `length x Ch` values, frame-interleaved, circular; emptied by `bind`                  |
/// | Reads      | truncated, linear, Hermite: 1, 2, 4 points, `before` 0, 1, 2, `after` 0, 0, 1         |
/// | Time       | from a frame the stage names; held to `line_least_frames` and `line_most_frames`      |
/// | Sum        | exact: the format's, or an `int64` in Q1.30; rounded once, half up, saturated         |
/// | Formats    | float, double, q15, q31, Q4.27 (Q0.32 fractions, Q1.30 weights)                       |
/// | Checks     | audit level, `check::index_out_of_range`; none at the boundary level                  |
/// | Limits     | a read across the write point; weights past 4 in Q1.30; a copy shares its frames      |
///
/// It assumes that a stage holds every time it reads to the line. Its requirements,
/// @reqref{CAT-LINE-001} to @reqref{CAT-LINE-011}, are in `requirements/line.sdoc`, its limits
/// @reqref{CAT-LINE-010} and @reqref{CAT-LINE-011}; the weights' are `delay_line`'s,
/// @reqref{CAT-DELAY-LINE-003} to @reqref{CAT-DELAY-LINE-005} and @reqref{CAT-DELAY-LINE-025}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_LINE_H
#define CATENAE_LINE_H

#include "catenae/compiler.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// How a delay line reads between frames.
enum class delay_read : std::uint8_t { truncated, linear, hermite };

/// The frames a read takes: its points.
template <delay_read Read>
inline constexpr std::uint32_t delay_read_points = Read == delay_read::truncated ? 1u
                                                   : Read == delay_read::linear  ? 2u
                                                                                 : 4u;

/// The frames a read takes that are older than its time.
template <delay_read Read>
inline constexpr std::uint32_t delay_read_before = Read == delay_read::truncated ? 0u
                                                   : Read == delay_read::linear  ? 1u
                                                                                 : 2u;

/// The frames a read takes that are newer than its time: Hermite's last point.
template <delay_read Read>
inline constexpr std::uint32_t delay_read_after = Read == delay_read::hermite ? 1u : 0u;

/// The longest whole time a line can be made for: past it `line_frames_for` does not fit 32 bits.
template <delay_read Read>
inline constexpr std::uint32_t delay_read_longest = 0xFFFFFFFEu - delay_read_before<Read>;


/// The frames a line holds so that a read's time may be `longest` frames behind the newest frame
/// it holds; `longest` is at most `delay_read_longest<Read>`.
template <delay_read Read>
constexpr std::uint32_t line_frames_for(std::uint32_t longest) noexcept {
    check_audit(longest <= delay_read_longest<Read>, check::index_out_of_range);
    return longest + delay_read_before<Read> + 1u;
}


/// The least whole time a read may have, its time counted from a frame `ahead` frames after the
/// newest frame the line holds: 0 the frame last pushed, 1 the frame not yet written, negative
/// an older frame.
template <delay_read Read>
constexpr std::uint32_t line_least_frames(std::int32_t ahead) noexcept {
    const std::int64_t least = std::int64_t{delay_read_after<Read>} + ahead;
    return least > 0 ? static_cast<std::uint32_t>(least) : 0u;
}


/// The most whole frames such a read may have in a line of `length` frames, which holds at least
/// `1 + delay_read_before<Read> - ahead` frames.
template <delay_read Read>
constexpr std::uint32_t line_most_frames(std::uint32_t length, std::int32_t ahead) noexcept {
    const auto under = static_cast<std::uint32_t>(std::int64_t{1} + delay_read_before<Read> - ahead);
    check_audit(length >= under, check::index_out_of_range);
    return length - under;
}


namespace detail {

    /// Whether a delay line is in fixed point: its fraction and its gains Q0.32, its weights Q1.30.
    template <typename S>
    inline constexpr bool k_delay_fixed = format_traits<S>::is_fixed_point;

    /// A fraction of a frame and a fade's gain: the format in float and double, else Q0.32.
    template <typename S>
    using delay_fraction_t = std::conditional_t<k_delay_fixed<S>, std::uint32_t, S>;

    /// A read's weight: the format in float and double, else Q1.30.
    template <typename S>
    using delay_weight_t = std::conditional_t<k_delay_fixed<S>, std::int32_t, S>;

} // namespace detail


/// One read: its whole frames, its fraction and its weights, oldest frame first.
template <typename S, delay_read Read>
struct delay_line_read {
    using fraction_type = detail::delay_fraction_t<S>; ///< the format, or Q0.32 in fixed point
    using weight_type   = detail::delay_weight_t<S>;   ///< the format, or Q1.30 in fixed point

    std::uint32_t                                    frames;   ///< the whole frames
    fraction_type                                    fraction; ///< the fraction of a frame
    std::array<weight_type, delay_read_points<Read>> weights;  ///< over the oldest frame read and those after it
};


namespace detail {

    /// The weights of a read at `frames` whole frames and a fraction `f` in `float` or `double`,
    /// oldest frame first; Hermite's over x[n-d-2] to x[n-d+1]. A feedback delay reads by them too.
    template <typename S, delay_read Read>
    constexpr delay_line_read<S, Read> delay_float_weights(std::uint32_t frames, S f) noexcept {
        delay_line_read<S, Read> r{frames, f > S{0} ? f : S{0}, {}}; // -0 is the fraction 0, so it starts no fade
        if constexpr (Read == delay_read::truncated) {
            r.weights[0] = S{1};
        }
        else if constexpr (Read == delay_read::linear) {
            r.weights[0] = f;        // x[n-d-1]
            r.weights[1] = S{1} - f; // x[n-d]
        }
        else {
            const S f2   = f * f;
            const S f3   = f2 * f;
            r.weights[0] = (S(-0.5) * f2) + (S(0.5) * f3);             // x[n-d-2]
            r.weights[1] = (S(0.5) * f) + (S(2) * f2) - (S(1.5) * f3); // x[n-d-1]
            r.weights[2] = S{1} - (S(2.5) * f2) + (S(1.5) * f3);       // x[n-d]
            r.weights[3] = (S(-0.5) * f) + f2 - (S(0.5) * f3);         // x[n-d+1]
        }
        return r;
    }


    /// A Q1.30 weight's size.
    constexpr std::int64_t delay_weight_size(std::int32_t w) noexcept {
        return w < 0 ? -std::int64_t{w} : std::int64_t{w};
    }


    /// The weights of a read at `frames` whole frames and `q` / 2^32 in q15, q31 or Q4.27, in Q1.30
    /// from 64-bit integers: f^2 and f^3 in Q0.32 each rounded half up, each weight's double in 2^-32
    /// rounded once half up, and the largest (the first of equals) taking what the others leave of
    /// 1, so they sum to 1 exactly. A feedback delay reads by them too.
    template <typename S, delay_read Read>
    constexpr delay_line_read<S, Read> delay_fixed_weights(std::uint32_t frames, std::uint32_t q) noexcept {
        delay_line_read<S, Read> r{frames, q, {}};
        if constexpr (Read == delay_read::truncated) {
            r.weights[0] = std::int32_t{0x40000000}; // 1 in Q1.30
        }
        else if constexpr (Read == delay_read::linear) {
            const std::uint32_t w0 = static_cast<std::uint32_t>((std::uint64_t{q} + 2u) >> 2u);
            r.weights[0]           = narrow<std::int32_t>(w0);                             // x[n-d-1]
            r.weights[1]           = narrow<std::int32_t>((std::uint32_t{1} << 30u) - w0); // x[n-d]
        }
        else {
            const std::uint64_t one = std::uint64_t{1} << 32u;
            const auto          f1  = narrow<std::int64_t>(std::uint64_t{q});
            const auto          f2  = narrow<std::int64_t>(((std::uint64_t{q} * q) + (one >> 1u)) >> 32u);
            const auto          f3  = narrow<std::int64_t>(((static_cast<std::uint64_t>(f2) * q) + (one >> 1u)) >> 32u);
            const std::int64_t  two[4] = {-f2 + f3, f1 + (4 * f2) - (3 * f3),
                                          narrow<std::int64_t>(2u * one) - (5 * f2) + (3 * f3), -f1 + (2 * f2) - f3};
            std::int64_t        sum    = 0;
            std::size_t         most   = 0;
            for (std::size_t j = 0; j < 4u; ++j) {
                r.weights[j] = narrow<std::int32_t>(shift_right<std::int64_t>(two[j] + 4, 3));
                sum += r.weights[j];
                if (delay_weight_size(r.weights[j]) > delay_weight_size(r.weights[most])) {
                    most = j;
                }
            }
            r.weights[most] = narrow<std::int32_t>(r.weights[most] + (std::int64_t{0x40000000} - sum));
        }
        return r;
    }

} // namespace detail


/// The read at `frames` whole frames and a `fraction` of a frame: its weights, oldest frame
/// first, in the format from a fraction on [0, 1], or in Q1.30 from a Q0.32 fraction in fixed
/// point.
template <typename S, delay_read Read>
constexpr delay_line_read<S, Read> delay_weights(std::uint32_t frames, detail::delay_fraction_t<S> fraction) noexcept {
    if constexpr (detail::k_delay_fixed<S>) {
        return detail::delay_fixed_weights<S, Read>(frames, fraction);
    }
    else {
        return detail::delay_float_weights<S, Read>(frames, fraction);
    }
}


/// A line over a backing: the caller's values as frames in a circle, where the next is written,
/// and the reads of it. A state holds one; all zeros, it views nothing. At the audit level each
/// member checks what it indexes; at the boundary level none does, and a stage holds its times
/// to `line_least_frames` and `line_most_frames`.
template <typename S, std::size_t Ch>
struct line {
    using value_type = storage_t<S>;                                                  ///< a value of the line
    using sum_type   = std::conditional_t<detail::k_delay_fixed<S>, std::int64_t, S>; ///< a read's exact sum

    value_type*   values; ///< the backing, frame-interleaved; null until bound
    std::uint32_t length; ///< the frames it holds
    std::uint32_t write;  ///< the frame the next push writes

    /// The values `frames` frames are, or the largest `std::size_t` where that passes it.
    static constexpr std::size_t values_for(std::size_t frames) noexcept {
        return frames > SIZE_MAX / Ch ? SIZE_MAX : frames * Ch;
    }

    /// Views the first `frames` frames of `backing`, empties them, and writes next at frame 0.
    void bind(span<value_type> backing, std::uint32_t frames) noexcept {
        const std::size_t size = values_for(frames);
        check_audit(frames != 0u && size <= backing.size(), check::index_out_of_range);
        value_type* const to = backing.data();
        for (std::size_t i = 0; i < size; ++i) {
            to[i] = value_type{};
        }
        values = to;
        length = frames;
        write  = 0u;
    }

    /// The frame after `index`, around the line's end.
    CATENAE_ALWAYS_INLINE constexpr std::uint32_t after(std::uint32_t index) const noexcept {
        check_audit(index < length, check::index_out_of_range);
        return index + 1u == length ? 0u : index + 1u;
    }

    /// The frame before `index`, around the line's start: `before(write)` is the newest frame held.
    CATENAE_ALWAYS_INLINE constexpr std::uint32_t before(std::uint32_t index) const noexcept {
        check_audit(index < length, check::index_out_of_range);
        return index == 0u ? length - 1u : index - 1u;
    }

    /// Frame `index`, its `Ch` values.
    CATENAE_ALWAYS_INLINE value_type* frame(std::uint32_t index) const noexcept {
        check_audit(values != nullptr && index < length, check::index_out_of_range);
        return values + (static_cast<std::size_t>(index) * Ch);
    }

    /// Writes one frame and returns where; the next is written after it.
    CATENAE_ALWAYS_INLINE std::uint32_t push(const value_type* in) noexcept {
        const std::uint32_t w = write;
        check_audit(values != nullptr && w < length, check::index_out_of_range);
        for (std::size_t c = 0; c < Ch; ++c) {
            values[(w * Ch) + c] = in[c];
        }
        write = w + 1u == length ? 0u : w + 1u;
        return w;
    }

    /// Read `r` of channel `c`, its time counted back from frame `from`: the exact sum of its
    /// weights' products, in fixed point in Q1.30 of the value.
    template <delay_read Read>
    CATENAE_ALWAYS_INLINE sum_type sum(const delay_line_read<S, Read>& r, std::uint32_t from,
                                       std::size_t c) const noexcept {
        constexpr std::size_t points = delay_read_points<Read>;
        const std::uint32_t   n      = length;
        check_audit(values != nullptr && from < n && c < Ch
                        && r.frames <= n - delay_read_before<Read> && n >= delay_read_before<Read>,
                    check::index_out_of_range);
        std::uint32_t     b = oldest_in<Read>(n, from, r.frames);
        const value_type* x = values;
        if constexpr (points == 1u) {
            if constexpr (detail::k_delay_fixed<S>) {
                return shift_left(std::int64_t{x[(b * Ch) + c]}, 30);
            }
            else {
                return x[(b * Ch) + c];
            }
        }
        else {
            sum_type y = sum_type{0};
            if (b + points <= n) {
                for (std::size_t j = 0; j < points; ++j) {
                    y += static_cast<sum_type>(r.weights[j]) * x[((b + j) * Ch) + c];
                }
            }
            else {
                // Around the end: the frames before it, then from frame 0, in the same order.
                std::size_t j = 0;
                for (; j < points && b + j < n; ++j) {
                    y += static_cast<sum_type>(r.weights[j]) * x[((b + j) * Ch) + c];
                }
                for (std::size_t k = 0; j < points; ++j, ++k) {
                    y += static_cast<sum_type>(r.weights[j]) * x[(k * Ch) + c];
                }
            }
            return y;
        }
    }

    /// A sum as a value: itself, or in fixed point rounded once, half up, by 30 bits and saturated.
    static CATENAE_ALWAYS_INLINE value_type rounded(sum_type y) noexcept {
        if constexpr (detail::k_delay_fixed<S>) {
            return clamp_sat<value_type>(shift_right(y + std::int64_t{0x20000000}, 30));
        }
        else {
            return y;
        }
    }

    /// Read `r` of channel `c` as a value: a truncated read's a copy, any other's its sum rounded.
    template <delay_read Read>
    CATENAE_ALWAYS_INLINE value_type read(const delay_line_read<S, Read>& r, std::uint32_t from,
                                          std::size_t c) const noexcept {
        if constexpr (delay_read_points<Read> == 1u) {
            check_audit(values != nullptr && from < length && c < Ch && r.frames <= length, check::index_out_of_range);
            return values[(oldest_in<Read>(length, from, r.frames) * Ch) + c];
        }
        else {
            return rounded(sum(r, from, c));
        }
    }

  private:
    /// The oldest frame a read takes whose time is `frames` frames before frame `from`, in a line
    /// of `n` frames: the caller's copy of the length.
    template <delay_read Read>
    static CATENAE_ALWAYS_INLINE constexpr std::uint32_t oldest_in(std::uint32_t n, std::uint32_t from,
                                                                   std::uint32_t frames) noexcept {
        const std::uint32_t back = frames + delay_read_before<Read>;
        return from >= back ? from - back : from + (n - back);
    }
};


CATENAE_END_NAMESPACE

#endif // CATENAE_LINE_H
