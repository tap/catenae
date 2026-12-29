/// @file svf_kernel.h
/// @brief The state-variable filter's section, one frame at a time: the kernel under `svf`, the
/// types its words are held in, and what a ramp frame makes of them.
///
/// A section is five numbers, its row: `g`, `k` and three mixes; two derived from them, `a1`, the
/// reciprocal of 1 + g (g + k), and `a2 = g a1`; and two states a channel, twice the trapezoidal
/// integrators' own. A frame is the second of Simper's listings ("Solving the continuous SVF
/// equations using trapezoidal integration and equivalent currents", Cytomic, 2013): six
/// multiplications, two doublings and seven additions, each line one statement. The two states are
/// the same quantities whatever `g` is, so a row that changes between frames does not reinterpret
/// them (Zavalishin, "The Art of VA Filter Design", rev. 2.1.2, chapter 3). A frame is in two
/// parts: `svf_advance` moves the states on and returns `v1` and `v2`, and `svf_frame` mixes them
/// with the input, so what takes a section's nodes and no mix (`catenae/detail/band_nodes.h`) runs
/// the advance `svf` runs. A floating format holds every word in the sample's type; a fixed one
/// holds the row, `a1` and `a2` in an int32, the ramp's step in an int64 and the states in an
/// int64, or in an int32 for q15. The damping of the words as they are held, `1 - a1 - g a2`, is
/// half what a frame takes from the determinant of the section's transition, and is computed
/// exactly, the same bits under any flags: each of its products is exact by Dekker's method ("A
/// floating-point technique for extending the available precision", Numerische Mathematik 18,
/// 1971).
///
/// | Contract    |                                                                                                    |
/// |-------------|----------------------------------------------------------------------------------------------------|
/// | Frame       | `v3 = v0 - ic2; v1 = a1 ic1 + a2 v3; v2 = ic2 + g v1; ic1 = 2 v1 - ic1; ic2 = 2 v2 - ic2`          |
/// | Output      | `y = m0 v0 + m1 v1 + m2 v2`                                                                        |
/// | Words       | floating: the sample's type; fixed: row, `a1`, `a2` int32, step int64, states int64 (q15: int32)   |
/// | Ramp        | a word with r frames left is `goal - step r`, `g` and `k` not below their floor                    |
/// | Damping     | `1 - a1 - g a2` of the words as held, exactly                                                      |
/// | Contraction | pinned with it off; the damping is the same bits under any flags                                   |
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DETAIL_SVF_KERNEL_H
#define CATENAE_DETAIL_SVF_KERNEL_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/detail/iir_fixed.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/shift.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The type a design in S is made in: double for double, float for every other format.
    template <typename S>
    using svf_real_t = std::conditional_t<std::is_same<S, double>::value, double, float>;

    /// One of a row's numbers, and `a1` and `a2`: the sample's own type when it floats, an
    /// int32 for a fixed-point format.
    template <typename S>
    using svf_word_t = std::conditional_t<format_traits<S>::is_fixed_point, std::int32_t, storage_t<S>>;

    /// A frame's change of a word while a ramp runs: the word's type when it floats, an int64
    /// for a fixed-point format, whose step keeps fraction bits its word does not have.
    template <typename S>
    using svf_step_t = std::conditional_t<format_traits<S>::is_fixed_point, std::int64_t, storage_t<S>>;

    /// One of a section's two states: the sample's own type when it floats; for a fixed-point
    /// format an int64, or an int32 for q15, each wider than its sample.
    template <typename S>
    using svf_state_t =
        std::conditional_t<format_traits<S>::is_fixed_point,
                           std::conditional_t<sizeof(storage_t<S>) == sizeof(std::int16_t), std::int32_t, std::int64_t>,
                           storage_t<S>>;

    /// A section's row: g, k, m0, m1, m2.
    template <typename W>
    using svf_row = std::array<W, 5>;

    /// What a frame derives from a row: a1, then a2.
    template <typename W>
    using svf_pair = std::array<W, 2>;

    /// The least and the greatest `k` a row may hold, a Q of 100 and of 1/16.
    template <typename T>
    inline constexpr T k_svf_k_low = static_cast<T>(0.01);
    template <typename T>
    inline constexpr T k_svf_k_high = static_cast<T>(16.0);

    /// The longest ramp, in frames: 2^24, every count up to which a float holds exactly.
    inline constexpr std::uint32_t k_svf_max_ramp_frames = 16777216;

    /// `a1` and `a2` of a row's `g` and `k`: one division and one multiplication.
    template <typename T>
    constexpr svf_pair<T> svf_derived(T g, T k) noexcept {
        const T a1 = T{1} / (T{1} + g * (g + k));
        const T a2 = g * a1;
        return {a1, a2};
    }

    /// What a frame's advance gives: the outputs of the section's two integrators.
    template <typename T>
    struct svf_nodes {
        T v1; ///< the band-pass, of gain 1/k at the corner
        T v2; ///< the low-pass
    };

    /// One frame's advance of one section: `v1` and `v2` for the input `v0`, the states `ic` moved
    /// on, by the section's `g` and its derived pair; no mix is formed.
    template <typename T>
    CATENAE_ALWAYS_INLINE constexpr svf_nodes<T> svf_advance(T g, const svf_pair<T>& derived, svf_pair<T>& ic,
                                                             T v0) noexcept {
        const T v3 = v0 - ic[1];
        const T v1 = derived[0] * ic[0] + derived[1] * v3;
        const T v2 = ic[1] + g * v1;
        ic[0]      = T{2} * v1 - ic[0];
        ic[1]      = T{2} * v2 - ic[1];
        return {v1, v2};
    }

    /// One frame of one section: its output for the input `v0`, the states `ic` moved on.
    template <typename T>
    constexpr T svf_frame(const svf_row<T>& row, const svf_pair<T>& derived, svf_pair<T>& ic, T v0) noexcept {
        const svf_nodes<T> v = svf_advance(row[0], derived, ic, v0);
        return row[2] * v0 + row[3] * v.v1 + row[4] * v.v2;
    }

    /// A section's row with `remaining` frames of ramp left: each word its goal less that many
    /// steps, `g` and `k` not below their floor; the goal's own words when none is left.
    template <typename T>
    constexpr svf_row<T> svf_ramp_row(const svf_row<T>& goal, const svf_row<T>& step, const svf_pair<T>& floor,
                                      std::uint32_t remaining) noexcept {
        if (remaining == 0) {
            return goal;
        }
        const T    left = static_cast<T>(remaining);
        svf_row<T> row{};
        for (std::size_t j = 0; j < 5; ++j) {
            row[j] = goal[j] - step[j] * left;
        }
        for (std::size_t j = 0; j < 2; ++j) {
            row[j] = row[j] < floor[j] ? floor[j] : row[j];
        }
        return row;
    }

    /// Whether x is finite: false for a NaN or an infinity.
    template <typename T>
    constexpr bool svf_finite(T x) noexcept {
        return x <= std::numeric_limits<T>::max() && x >= -std::numeric_limits<T>::max();
    }

    /// x as a part of at most half its bits and the rest, exactly (Veltkamp's split, by 2^12 in
    /// float and 2^27 in double). The one product is by a power of two, which is exact, so the
    /// sum it feeds is the same bits whether or not a compiler fuses the two.
    template <typename T>
    constexpr std::array<T, 2> svf_split(T x) noexcept {
        constexpr T scale = std::numeric_limits<T>::digits == 24 ? T{4096} : T{134217728};
        const T     c     = x * scale + x;
        const T     high  = c - (c - x);
        return {high, x - high};
    }

    /// `sum + term` and what that addition rounded away, exactly (Knuth's two-sum), the
    /// rounded sum left in `sum`.
    template <typename T>
    constexpr T svf_two_sum(T& sum, T term) noexcept {
        const T s    = sum + term;
        const T bb   = s - sum;
        const T lost = (sum - (s - bb)) + (term - bb);
        sum          = s;
        return lost;
    }

    /// `1 - a1 - g a2` of three words as they are held, with no rounding that matters: half of
    /// what a frame takes from the determinant of the section's transition, which is
    /// `1 - 2 (1 - a1 - g a2)`. A difference of nearly equal numbers: the product is formed
    /// from the halves of its factors, each partial product exact, and the six terms are summed
    /// with what each addition rounded away.
    template <typename T>
    constexpr T svf_half_damping(T g, T a1, T a2) noexcept {
        const std::array<T, 2> gs    = svf_split(g);
        const std::array<T, 2> as    = svf_split(a2);
        const std::array<T, 5> terms = {-a1, -(gs[0] * as[0]), -(gs[0] * as[1]), -(gs[1] * as[0]), -(gs[1] * as[1])};
        T                      sum   = T{1};
        T                      lost  = T{0};
        for (const T term : terms) {
            lost += svf_two_sum(sum, term);
        }
        return sum + lost;
    }

    /// Whether three words are damped as their row asks: `1 - a1 - g a2` above 0 and within an
    /// eighth of `k a2`, the row's own. Products by constants, compared: nothing a compiler
    /// can fuse.
    template <typename T>
    constexpr bool svf_damped(T g, T k, T a1, T a2) noexcept {
        const T half  = svf_half_damping(g, a1, a2);
        const T ideal = k * a2;
        return half > T{0} && half * T{8} >= ideal * T{7} && half * T{8} <= ideal * T{9};
    }

    // --- Fixed point ---------------------------------------------------------------------------
    //
    // One frame for q15, q31 and Q4.27, over a state of either width. A row's words are Q5.26 and
    // `a1` and `a2` Q1.30, in int32. A q31 or Q4.27 state is an int64 whose format's full scale is
    // 2^55, 8 bits under the word's top, so it holds 256 full scales and 24 bits below the
    // sample's last; a q15 state is an int32 whose full scale is 2^25, 6 bits under its top, so it
    // holds 64 full scales and 10 bits below. The two states saturate at 180/256 of the word and
    // what one section hands the next at 64/256, which keep every node in its word: 180 and 64
    // full scales in an int64, 45 and 16 in an int32. Every sum is exact, in 96 bits over an int64
    // state and in an int64 over an int32 one, and rounds half up.

    /// 1 in a row's words, Q5.26, and in `a1`'s, Q1.30.
    inline constexpr std::int32_t k_svf_row_one  = 67108864;
    inline constexpr std::int32_t k_svf_pair_one = 1073741824;

    /// The bits under the top of a fixed state T at which its format's full scale stands: 8 in an
    /// int64, 6 in an int32.
    template <typename T>
    inline constexpr int k_svf_headroom = sizeof(T) == sizeof(std::int64_t) ? 8 : 6;

    /// A fixed state's limit in T, 180/256 of its word.
    template <typename T>
    inline constexpr T k_svf_state_limit = static_cast<T>(std::uint64_t{180} << (8u * sizeof(T) - 9u));

    /// What a fixed section hands the next, at most, in T: 64/256 of the word.
    template <typename T>
    inline constexpr T k_svf_joint_limit = static_cast<T>(std::uint64_t{64} << (8u * sizeof(T) - 9u));

    /// The bits a state holds below a sample's last in S: 10 in q15, 24 in q31 and Q4.27.
    template <typename S>
    inline constexpr int k_svf_below = 8 * static_cast<int>(sizeof(svf_state_t<S>)) - k_svf_headroom<svf_state_t<S>>
                                       - 8 * static_cast<int>(sizeof(storage_t<S>));

    /// What a ramp keeps of each section beside its steps: the lower ends of `g` and `k` where
    /// the words float; where they are fixed, the divisor of the frame before's `a1`, which
    /// seeds the next one's.
    template <typename S, bool Fixed = format_traits<S>::is_fixed_point>
    struct svf_ramp_memo {
        svf_pair<storage_t<S>> floor; ///< the least of `g` and of `k` the ramp holds
    };

    template <typename S>
    struct svf_ramp_memo<S, true> {
        std::uint64_t divisor; ///< 2^52 + g (g + k) of the words the frame before applied
    };

    /// 2^52 + g (g + k) of two positive Q5.26 words, exactly: 2^82 over it is `a1` in Q1.30.
    constexpr std::uint64_t svf_divisor(std::int32_t g, std::int32_t k) noexcept {
        const auto ug = static_cast<std::uint64_t>(g);
        return (std::uint64_t{1} << 52u) + ug * (ug + static_cast<std::uint64_t>(k));
    }

    /// One Newton step toward 2^82 / d from `r`: floor(r (2^83 - d r) / 2^82), each product
    /// exact in 32-bit limbs. `r` within a part in 2^8 of the root, so the difference is
    /// positive; whatever its side, the step lands below the root by at most an LSB and a part
    /// of the square of its error.
    constexpr std::uint32_t svf_newton(std::uint32_t r, std::uint64_t d) noexcept {
        constexpr std::uint64_t low = 0xffffffffu;
        const std::uint64_t     p0  = (d & low) * r;
        const std::uint64_t     p1  = (d >> 32u) * r;
        const std::uint64_t     mid = (p0 >> 32u) + (p1 & low);
        const std::uint64_t     mlo = (p0 & low) | (mid << 32u);
        const std::uint64_t     mhi = (p1 >> 32u) + (mid >> 32u);
        // n = 2^83 - d r, as nhi 2^64 + nlo.
        const std::uint64_t nlo = std::uint64_t{0} - mlo;
        const std::uint64_t nhi = (std::uint64_t{1} << 19u) - mhi - (mlo != 0u ? 1u : 0u);
        const std::uint64_t q0  = (nlo & low) * r;
        const std::uint64_t q1  = (nlo >> 32u) * r;
        const std::uint64_t c   = (q0 >> 32u) + (q1 & low);
        const std::uint64_t top = nhi * r + (q1 >> 32u) + (c >> 32u); // floor(r n / 2^64)
        return static_cast<std::uint32_t>(top >> 18u);
    }

    /// `a1` of a divisor, Q1.30: a 32-bit quotient, some 20 bits right, and one Newton step.
    constexpr std::uint32_t svf_reciprocal(std::uint64_t d) noexcept {
        return svf_newton(static_cast<std::uint32_t>((std::uint64_t{1} << 50u) / (d >> 32u)), d);
    }

    /// `a2 = g a1` in Q1.30, rounded half up.
    constexpr std::int32_t svf_a2(std::int32_t g, std::uint32_t a1) noexcept {
        return static_cast<std::int32_t>((static_cast<std::uint64_t>(g) * a1 + (std::uint64_t{1} << 25u)) >> 26u);
    }

    /// `a1` and `a2` of a fixed row's `g` and `k`, both positive.
    constexpr svf_pair<std::int32_t> svf_derived(std::int32_t g, std::int32_t k) noexcept {
        const std::uint32_t a1 = svf_reciprocal(svf_divisor(g, k));
        return {static_cast<std::int32_t>(a1), svf_a2(g, a1)};
    }

    /// Whether a fixed section's words are damped as its row asks: `1 - a1 - g a2`, exactly in 56
    /// fraction bits, above 0 and within an eighth of `k a2`. `k a2` is below 1, so no product
    /// leaves its word.
    constexpr bool svf_damped(std::int32_t g, std::int32_t k, std::int32_t a1, std::int32_t a2) noexcept {
        const std::int64_t half =
            (std::int64_t{k_svf_pair_one} - a1) * std::int64_t{k_svf_row_one} - static_cast<std::int64_t>(g) * a2;
        const std::int64_t ideal = static_cast<std::int64_t>(k) * a2;
        return half > 0 && half * 8 >= ideal * 7 && half * 8 <= ideal * 9;
    }

    /// Whether a fixed section's mixes keep the sum its output is formed in within its word, 96
    /// bits over an int64 state and 64 over an int32: with its input within 64/256 of the state's
    /// word, `v1` within 242/256 and `v2` within it, the mixes so weighted below 2^40 in the words;
    /// and none of them -32, whose magnitude no word holds.
    constexpr bool svf_sum_fits(const svf_row<std::int32_t>& row) noexcept {
        constexpr std::int32_t least = std::numeric_limits<std::int32_t>::min();
        const auto             size  = [](std::int32_t m) noexcept -> std::int64_t {
            return m < 0 ? -static_cast<std::int64_t>(m) : static_cast<std::int64_t>(m);
        };
        return row[2] != least && row[3] != least && row[4] != least
               && 64 * size(row[2]) + 242 * size(row[3]) + 256 * size(row[4]) < std::int64_t{1099511627776};
    }

    /// A positive bound of a row's number in its words, Q5.26, rounded.
    constexpr std::int32_t svf_word_of(float x) noexcept {
        return static_cast<std::int32_t>(x * 67108864.0f + 0.5f);
    }

    /// A fixed word's step for a ramp of `frames` frames from `now` to `goal`: the difference
    /// with 30 fraction bits, over the frames, toward zero.
    constexpr std::int64_t svf_ramp_step(std::int32_t now, std::int32_t goal, std::uint32_t frames) noexcept {
        return shift_left(static_cast<std::int64_t>(goal) - now, 30) / static_cast<std::int64_t>(frames);
    }

    /// A fixed section's row with `remaining` frames of ramp left: each word its goal less that
    /// many steps, the fraction floored; between the ramp's two ends with no clamp, and the
    /// goal's own words when none is left.
    constexpr svf_row<std::int32_t> svf_ramp_row(const svf_row<std::int32_t>& goal, const svf_row<std::int64_t>& step,
                                                 std::uint32_t remaining) noexcept {
        svf_row<std::int32_t> row{};
        for (std::size_t j = 0; j < 5; ++j) {
            row[j] =
                static_cast<std::int32_t>(goal[j] - shift_right(step[j] * static_cast<std::int64_t>(remaining), 30));
        }
        return row;
    }

    /// An exact sum of int32 x int64 products, `high 2^32 + low`, each product formed from two of
    /// int32 x int32: with d's high word `dh` and its low word read as signed, `dl`, d is
    /// `(dh + [dl < 0]) 2^32 + dl`. `low` takes two products before `carry()` moves it into
    /// `high`; the sums the kernel forms are below 2^95, so `high` stays in its word.
    struct svf_sum {
        std::int64_t high; ///< the part in units of 2^32
        std::int64_t low;  ///< the rest, any int64

        /// += c d, exactly. The high word is read from the unsigned word, so that a compiler
        /// for a 32-bit target keeps each product 32 x 32.
        constexpr void add(std::int32_t c, std::int64_t d) noexcept {
            const auto dh =
                twos_complement<std::int32_t>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(d) >> 32u));
            const std::int32_t dl  = low_word(d);
            const std::int32_t lsb = shift_right(dl, 31); // -1 where dl < 0
            high += static_cast<std::int64_t>(c) * dh + static_cast<std::int64_t>(c & lsb);
            low += static_cast<std::int64_t>(c) * dl;
        }

        /// += d 2^26, exactly, with no product: d's bits above its sixth in `high`, the six below
        /// in `low`.
        constexpr void add_row_one(std::int64_t d) noexcept {
            high += shift_right(d, 6);
            low += static_cast<std::int64_t>(static_cast<std::uint64_t>(d) & 63u) * std::int64_t{k_svf_row_one};
        }

        /// `low` above 2^32 moved into `high`, so that `low` can take two more products.
        constexpr void carry() noexcept {
            high += shift_right(low, 32);
            low = static_cast<std::int64_t>(static_cast<std::uint64_t>(low) & 0xffffffffu);
        }

        /// floor((sum + 2^(shift - 1)) / 2^shift) for shift 1 to 66, where it fits an int64.
        constexpr std::int64_t rounded(int shift) const noexcept {
            const std::int64_t h = high + shift_right(low, 32);
            const auto         l = static_cast<std::uint64_t>(low) & 0xffffffffu;
            if (shift > 32) {
                // l / 2^32 is below 1 and moves no floor: floor((h + 2^(shift - 33)) / 2^(shift -
                // 32)), as floor((floor(h / 2^(shift - 33)) + 1) / 2), which no sum overflows.
                return shift_right(shift_right(h, shift - 33) + 1, 1);
            }
            const std::uint64_t r  = l + (std::uint64_t{1} << static_cast<unsigned>(shift - 1));
            const int           up = 32 - shift;
            return shift_left(h + static_cast<std::int64_t>(r >> 32u), up)
                   + static_cast<std::int64_t>((r & 0xffffffffu) >> static_cast<unsigned>(shift));
        }

        /// The same, clamped to [least, most], for a sum of any size below 2^95.
        constexpr std::int64_t rounded(int shift, std::int64_t least, std::int64_t most) const noexcept {
            const std::int64_t h = high + shift_right(low, 32);
            if (shift > 32) {
                const std::int64_t q = shift_right(shift_right(h, shift - 33) + 1, 1);
                return q < least ? least : (q > most ? most : q);
            }
            const auto          l   = static_cast<std::uint64_t>(low) & 0xffffffffu;
            const std::uint64_t r   = l + (std::uint64_t{1} << static_cast<unsigned>(shift - 1));
            const std::int64_t  top = h + static_cast<std::int64_t>(r >> 32u);
            const int           up  = 32 - shift;
            // The sum is top 2^up and a part below 2^up: past a bound's own top 2^up, past it.
            if (top > shift_right(most, up)) {
                return most;
            }
            if (top < shift_right(least, up)) {
                return least;
            }
            const std::int64_t q =
                shift_left(top, up) + static_cast<std::int64_t>((r & 0xffffffffu) >> static_cast<unsigned>(shift));
            return q < least ? least : (q > most ? most : q);
        }
    };

    /// An exact sum of int32 x int32 products in an int64, for the int32 state's kernel, whose
    /// sums are below 2^63. Its roundings are `svf_sum`'s.
    struct svf_sum64 {
        std::int64_t value; ///< the sum

        /// += c d, exactly.
        constexpr void add(std::int32_t c, std::int32_t d) noexcept {
            value += static_cast<std::int64_t>(c) * d;
        }

        /// floor((sum + 2^(shift - 1)) / 2^shift) for shift 1 to 63, as floor((floor(sum /
        /// 2^(shift - 1)) + 1) / 2), which no sum overflows.
        constexpr std::int64_t rounded(int shift) const noexcept {
            return shift_right(shift_right(value, shift - 1) + 1, 1);
        }

        /// The same, clamped to [least, most].
        constexpr std::int64_t rounded(int shift, std::int64_t least, std::int64_t most) const noexcept {
            const std::int64_t q = rounded(shift);
            return q < least ? least : (q > most ? most : q);
        }
    };

    /// The sum a frame over a state T forms its nodes in: 96 bits over an int64, 64 over an int32.
    template <typename T>
    using svf_sum_t = std::conditional_t<std::is_same<T, std::int64_t>::value, svf_sum, svf_sum64>;

    /// 2 v - ic saturated at the int64 state's limit, for `ic` within it and `v` within the word:
    /// past the limit by comparisons that cannot overflow, else the difference modulo 2^64.
    constexpr std::int64_t svf_twice_less(std::int64_t v, std::int64_t ic) noexcept {
        constexpr std::int64_t limit = k_svf_state_limit<std::int64_t>;
        constexpr std::int64_t half  = limit / 2;
        const std::int64_t     h     = shift_right(ic, 1);
        const std::int64_t     odd   = ic - shift_left(h, 1);
        if (v > h + half) {
            return limit;
        }
        if (v < h - half + odd) {
            return -limit;
        }
        return twos_complement<std::int64_t>(static_cast<std::uint64_t>(v) * 2u - static_cast<std::uint64_t>(ic));
    }

    /// 2 v - ic saturated at the int32 state's limit, exactly in an int64.
    constexpr std::int32_t svf_twice_less(std::int32_t v, std::int32_t ic) noexcept {
        constexpr std::int64_t limit = k_svf_state_limit<std::int32_t>;
        const std::int64_t     twice = 2 * static_cast<std::int64_t>(v) - ic;
        return static_cast<std::int32_t>(twice > limit ? limit : (twice < -limit ? -limit : twice));
    }

    /// One frame's advance of one fixed section over int64 states, for an input within the joint's
    /// limit and states within theirs: `v1` and `v2` in a state's format, the states moved on. `v1`
    /// is within the word by the limits; `v2` is clamped to it, where `ic2` saturates whatever it
    /// was. Clang is told to inline it, and left to choose its q31 filters cost Hexagon more; GCC
    /// chooses, and told to, its q31 ramps cost a Cortex-M more.
    CATENAE_CLANG_ALWAYS_INLINE svf_nodes<std::int64_t> svf_advance(std::int32_t                  g,
                                                                    const svf_pair<std::int32_t>& derived,
                                                                    svf_pair<std::int64_t>&       ic,
                                                                    std::int64_t                  v0) noexcept {
        constexpr std::int64_t most = std::numeric_limits<std::int64_t>::max();
        const std::int64_t     v3   = v0 - ic[1];
        svf_sum                s1{0, 0};
        s1.add(derived[0], ic[0]);
        s1.add(derived[1], v3);
        const std::int64_t v1 = s1.rounded(30);
        svf_sum            s2{0, 0};
        s2.add(g, v1);
        s2.add_row_one(ic[1]);
        const std::int64_t v2 = s2.rounded(26, -most, most);
        if constexpr (k_audit_level) {
            // v1 = rnd(s1, 30) is within the word when its sum is within 2^93.
            constexpr std::int64_t bound = 2305843009213693952; // 2^61
            check_audit(s1.high + shift_right(s1.low, 32) < bound && s1.high + shift_right(s1.low, 32) >= -bound,
                        check::invariant);
        }
        ic[0] = svf_twice_less(v1, ic[0]);
        ic[1] = svf_twice_less(v2, ic[1]);
        return {v1, v2};
    }

    /// The same advance over int32 states, q15's: every product int32 x int32 and every sum exact
    /// in an int64, `v1`'s within 2^61 by the limits.
    inline svf_nodes<std::int32_t> svf_advance(std::int32_t g, const svf_pair<std::int32_t>& derived,
                                               svf_pair<std::int32_t>& ic, std::int32_t v0) noexcept {
        constexpr std::int64_t most = std::numeric_limits<std::int32_t>::max();
        const auto             v3   = static_cast<std::int32_t>(static_cast<std::int64_t>(v0) - ic[1]);
        svf_sum64              s1{0};
        s1.add(derived[0], ic[0]);
        s1.add(derived[1], v3);
        const auto v1 = static_cast<std::int32_t>(s1.rounded(30));
        svf_sum64  s2{static_cast<std::int64_t>(ic[1]) * k_svf_row_one};
        s2.add(g, v1);
        const auto v2 = static_cast<std::int32_t>(s2.rounded(26, -most, most));
        if constexpr (k_audit_level) {
            // v1 = rnd(s1, 30) is within the word when its sum is within 2^61.
            constexpr std::int64_t bound = 2305843009213693952; // 2^61
            check_audit(s1.value < bound && s1.value >= -bound, check::invariant);
        }
        ic[0] = svf_twice_less(v1, ic[0]);
        ic[1] = svf_twice_less(v2, ic[1]);
        return {v1, v2};
    }

    /// One frame of one fixed section over int64 states: its advance, and `m0 v0 + m1 v1 + m2 v2`
    /// exactly, 26 fraction bits below a state's.
    inline svf_sum svf_frame(const svf_row<std::int32_t>& row, const svf_pair<std::int32_t>& derived,
                             svf_pair<std::int64_t>& ic, std::int64_t v0) noexcept {
        const svf_nodes<std::int64_t> v = svf_advance(row[0], derived, ic, v0);
        svf_sum                       out{0, 0};
        out.add(row[2], v0);
        out.add(row[3], v.v1);
        out.carry();
        out.add(row[4], v.v2);
        return out;
    }

    /// The same frame over int32 states, q15's, its sum in an int64 and below 2^63 by
    /// `svf_sum_fits`.
    inline svf_sum64 svf_frame(const svf_row<std::int32_t>& row, const svf_pair<std::int32_t>& derived,
                               svf_pair<std::int32_t>& ic, std::int32_t v0) noexcept {
        const svf_nodes<std::int32_t> v = svf_advance(row[0], derived, ic, v0);
        svf_sum64                     out{0};
        out.add(row[2], v0);
        out.add(row[3], v.v1);
        out.add(row[4], v.v2);
        return out;
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_SVF_KERNEL_H
