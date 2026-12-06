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
/// them (Zavalishin, "The Art of VA Filter Design", rev. 2.1.2, chapter 3). A floating format holds
/// every word in the sample's type; a fixed one holds the row, `a1` and `a2` in an int32 and the
/// ramp's step and the states in an int64, and its kernel is not written yet. The damping of the
/// words as they are held, `1 - a1 - g a2`, is half what a frame takes from the determinant of the
/// section's transition, and is computed exactly, the same bits under any flags: each of its
/// products is exact by Dekker's method ("A floating-point technique for extending the available
/// precision", Numerische Mathematik 18, 1971).
///
/// | Contract    |                                                                                                    |
/// |-------------|----------------------------------------------------------------------------------------------------|
/// | Frame       | `v3 = v0 - ic2; v1 = a1 ic1 + a2 v3; v2 = ic2 + g v1; ic1 = 2 v1 - ic1; ic2 = 2 v2 - ic2`          |
/// | Output      | `y = m0 v0 + m1 v1 + m2 v2`                                                                        |
/// | Words       | floating: in the sample's type; fixed: the row, `a1` and `a2` in int32, the step and states int64  |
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

#include "catenae/namespace.h"
#include "catenae/sample_format.h"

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

    /// One of a section's two states: the sample's own type when it floats, an int64 for a
    /// fixed-point format, wider than its sample.
    template <typename S>
    using svf_state_t = std::conditional_t<format_traits<S>::is_fixed_point, std::int64_t, storage_t<S>>;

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

    /// One frame of one section: its output for the input `v0`, the states `ic` moved on.
    template <typename T>
    constexpr T svf_frame(const svf_row<T>& row, const svf_pair<T>& derived, svf_pair<T>& ic, T v0) noexcept {
        const T v3 = v0 - ic[1];
        const T v1 = derived[0] * ic[0] + derived[1] * v3;
        const T v2 = ic[1] + row[0] * v1;
        ic[0]      = T{2} * v1 - ic[0];
        ic[1]      = T{2} * v2 - ic[1];
        return row[2] * v0 + row[3] * v1 + row[4] * v2;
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

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_SVF_KERNEL_H
