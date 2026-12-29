// Copyright 2026 Timothy Place

/// @file nodes.h
/// @brief The kernel seam: what a split and a band-pass need of the state-variable filter's section
/// that `catenae::svf`'s one mixed output does not give, in `float` and `double`.
///
/// Throwaway (docs/sketches/multiband). `catenae::svf` runs `detail::svf_frame`, which moves a
/// section's two states on and returns one number, `m0 v0 + m1 v1 + m2 v2`. A crossover's first
/// section feeds both its sides, so it wants the low and the high of one input from one state; a
/// compensating all-pass and a band-pass want their node and no mix. This header is that frame
/// with its nodes handed back, a first-order section in the same trapezoidal form, and the
/// designer's pieces every part shares.
///
/// A second-order section. Its words are the kernel's: `g`, the tangent of pi times the corner in
/// cycles per sample; `k`, 1/Q; and `a1 = 1 / (1 + g (g + k))`, `a2 = g a1`, derived by the
/// library's own `detail::svf_derived`. Its memory is the kernel's, two values a channel,
/// `pair<T>`: `[0]` is `ic1eq` and `[1]` `ic2eq`, twice the two integrators' states, the same
/// quantities whatever `g` is. `two_pole_tick()` is the kernel's five statements in their order, so
/// the states are `svf`'s bit for bit, and each node is formed as `svf`'s mix of that response forms
/// it: low is `v2`, band `v1`, high `(v0 - k v1) - v2`, the all-pass `v0 - (2 k) v1`. They equal
/// `svf`'s outputs except in the sign of a zero: `svf` adds the products of its zero mixes, which
/// turns a -0 into +0, and a node does not (seam/README.md counts them). The all-pass composed
/// from the nodes, `low - k band + high`, rounds three more times and is not `svf`'s: the kernel's
/// own form is the one to use.
///
/// A first-order section, which the library does not have. Its one word is `G = g / (1 + g)` and
/// its memory one value a channel, the integrator's state `s` (Zavalishin, "The Art of VA Filter
/// Design", rev. 2.1.2, 3.10): `v = G (x - s)`, low `v + s`, the state `low + v`, high `x - low`,
/// and its all-pass `low - high`. It is the bilinear transform of `1 / (s + 1)`, as the
/// second-order section is of `1 / (s^2 + k s + 1)`, so a split made of both keeps the analog
/// prototype's sums.
///
/// The designer's pieces. `g_of(f)` is the library's own tangent (src/svf_design.cpp's, which is
/// private there), compiled in src/nodes.cpp in each type, so a `float` design calls `tanf` alone;
/// `g_fit(f)` is `catenae::svf_fit_g`, a constant expression that calls nothing, for a design in
/// ROM. `butterworth_q` and `butterworth_k` give the Qs of the Butterworth low-pass of order 1 to
/// 16 (Oppenheim and Schafer, "Discrete-Time Signal Processing", 7.2), sharpest last, `k` as the
/// library's designer rounds it. `split_sections<T, Order>()` is one side of a two-way split of
/// order 1 to 16, 6 dB an octave a step: an odd order is a Butterworth pair, low and high of the
/// same order, and an even one Linkwitz-Riley, each side the Butterworth of half the order twice
/// (Linkwitz, "Active Crossover Networks for Noncoincident Drivers", JAES 24, 1976). Low plus high
/// is an all-pass, with the high side inverted where `split_inverts_high(Order)` says, at 2, 6, 10
/// and 14; `allpass_sections<T, Order>()` is that all-pass, which a band that did not pass through
/// a split is given so that the bands of a tree sum in phase (D'Appolito, "Active Realization of
/// Multiway All-Pass Crossover Systems", JAES 35, 1987).
///
/// Of `catenae::detail` it names `svf_pair`, `svf_derived`, `svf_finite`, `svf_damped`,
/// `k_svf_k_low`, `k_svf_k_high`, `k_svf_g_low` and `k_svf_g_high`, and it copies two things the
/// library keeps private: `svf_frame`'s first five statements and the designer's `g_of`.

#ifndef SKETCH_NODES_H
#define SKETCH_NODES_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/compiler.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"
#include "sketch/seam_tables.h"

namespace sketch {


    /// Two words of a second-order section: its derived `a1` and `a2`, or a channel's `ic1eq` and
    /// `ic2eq`. The kernel's own type, `std::array<T, 2>`.
    template <typename T>
    using pair = catenae::detail::svf_pair<T>;


    // --- A second-order section -------------------------------------------------------------------

    /// The three nodes one frame of a second-order section gives.
    template <typename T>
    struct two_pole_nodes {
        T low;  ///< the low-pass, the kernel's v2
        T band; ///< the band-pass of peak Q, the kernel's v1
        T high; ///< the high-pass, (v0 - k v1) - v2
    };


    /// `a1` and `a2` of a section's `g` and `k`, by the library's own function: one division and one
    /// multiplication, a constant expression.
    template <typename T>
    constexpr pair<T> two_pole_derived(T g, T k) noexcept {
        return catenae::detail::svf_derived(g, k);
    }


    /// Whether a section of these two words is one `catenae::svf_design<S>` would hold, for S `float`
    /// or `double`: both finite, `g` within the format's bounds, `k` from 1/100 to 16, and the derived
    /// words damped as the row asks. The library's `from_spec()` and `from_table()` ask the same.
    template <typename T>
    constexpr bool two_pole_accepted(T g, T k) noexcept {
        static_assert(std::is_same<T, float>::value || std::is_same<T, double>::value,
                      "sketch: the seam is float's or double's");
        if (!catenae::detail::svf_finite(g) || !catenae::detail::svf_finite(k)) {
            return false;
        }
        if (g < catenae::detail::k_svf_g_low<T> || g > catenae::detail::k_svf_g_high<T>
            || k < catenae::detail::k_svf_k_low<T> || k > catenae::detail::k_svf_k_high<T>) {
            return false;
        }
        const pair<T> derived = catenae::detail::svf_derived(g, k);
        return catenae::detail::svf_damped(g, k, derived[0], derived[1]);
    }


    /// One frame of one second-order section: its three nodes for the input `x`, the states `ic` moved
    /// on. The kernel's frame (`catenae::detail::svf_frame`) less its mix: the same five statements, so
    /// the same states, bit for bit. Always inlined, with the function after it: at `-Os` a compiler
    /// leaves a frame of this size out of line, which cost a crossover three to five times its
    /// instructions on a core with an FPU (crossover/README.md).
    template <typename T>
    constexpr CATENAE_ALWAYS_INLINE two_pole_nodes<T> two_pole_tick(T g, T k, const pair<T>& derived, pair<T>& ic,
                                                                    T x) noexcept {
        const T v3 = x - ic[1];
        const T v1 = derived[0] * ic[0] + derived[1] * v3;
        const T v2 = ic[1] + g * v1;
        ic[0]      = T{2} * v1 - ic[0];
        ic[1]      = T{2} * v2 - ic[1];
        return {v2, v1, (x - k * v1) - v2};
    }


    /// The section's all-pass from a frame's input and nodes, in the kernel's own form, `x - (2 k)
    /// band`: what `svf` forms for its all-pass mix.
    template <typename T>
    constexpr CATENAE_ALWAYS_INLINE T two_pole_allpass(T k, T x, const two_pole_nodes<T>& nodes) noexcept {
        return x - (T{2} * k) * nodes.band;
    }


    /// The section's notch from a frame's input and nodes, `x - k band`: what `svf` forms for its
    /// notch mix.
    template <typename T>
    constexpr T two_pole_notch(T k, T x, const two_pole_nodes<T>& nodes) noexcept {
        return x - k * nodes.band;
    }


    // --- A first-order section --------------------------------------------------------------------

    /// The two nodes one frame of a first-order section gives.
    template <typename T>
    struct one_pole_nodes {
        T low;  ///< the low-pass
        T high; ///< the high-pass, the input less the low-pass
    };


    /// A first-order section's one word, `G = g / (1 + g)`: one division, a constant expression.
    template <typename T>
    constexpr T one_pole_derived(T g) noexcept {
        return g / (T{1} + g);
    }


    /// One frame of one first-order section: its two nodes for the input `x`, the state `s` moved on.
    template <typename T>
    constexpr one_pole_nodes<T> one_pole_tick(T derived, T& s, T x) noexcept {
        const T v   = derived * (x - s);
        const T low = v + s;
        s           = low + v;
        return {low, x - low};
    }


    /// The section's all-pass from a frame's nodes, `low - high`.
    template <typename T>
    constexpr T one_pole_allpass(const one_pole_nodes<T>& nodes) noexcept {
        return nodes.low - nodes.high;
    }


    // --- The designer's pieces --------------------------------------------------------------------

    /// `g = tan(pi f)` of a corner in cycles per sample, by its reciprocal above a quarter of the rate,
    /// in the type it is given: the library's designer's own (src/svf_design.cpp), so a section whose
    /// `g` this makes is `svf`'s of that corner. Compiled, with contraction off (src/nodes.cpp); the
    /// `float` one calls `tanf` and nothing in `double`. It checks nothing: a corner is within
    /// `catenae::svf_min_frequency<S>` and `catenae::svf_max_frequency<S>`. Outside the audio path.
    float  g_of(float frequency) noexcept;
    double g_of(double frequency) noexcept;


    /// `g` of a corner in cycles per sample by the controlled filter's fit, `catenae::svf_fit_g(2 f)`:
    /// no maths library and a constant expression, so a design made of it is a constant in ROM. It is
    /// not `g_of()`'s bits; seam/README.md has how far it stands from the tangent.
    template <typename T>
    constexpr T g_fit(T frequency) noexcept {
        return catenae::svf_fit_g(frequency + frequency);
    }


    /// The highest order a split or a Butterworth here has.
    inline constexpr std::size_t max_order = 16;


    /// How many second-order sections the Butterworth of `order` has.
    constexpr std::size_t butterworth_pairs(std::size_t order) noexcept {
        return order / 2;
    }


    /// Whether the Butterworth of `order` has a real pole, a first-order section: an odd order's.
    constexpr bool butterworth_has_real_pole(std::size_t order) noexcept {
        return order % 2 != 0;
    }


    /// The Q of pair `i` of the Butterworth of `order`, 1 to 16: `1 / (2 sin((2j + 1) pi / (2 order)))`
    /// with j counted from the sharpest, the pairs in ascending Q, the sharpest last, as the library's
    /// designer holds orders 4 and 8. The table's double, cast.
    template <typename T>
    constexpr T butterworth_q(std::size_t order, std::size_t i) noexcept {
        return static_cast<T>(detail::k_butterworth_q[((order - 1) * (order - 1)) / 4 + i]);
    }


    /// The `k` of pair `i` of the Butterworth of `order`: 1 over its Q in T, one division, as the
    /// library's designer rounds it, so a section of it is `svf`'s.
    template <typename T>
    constexpr T butterworth_k(std::size_t order, std::size_t i) noexcept {
        return T{1} / butterworth_q<T>(order, i);
    }


    /// What a section of a list is.
    enum class section_kind : std::uint8_t {
        one_pole, ///< first order: one word, one value of memory a channel
        two_pole, ///< second order: `g`, `k`, `a1`, `a2`, two values of memory a channel
    };


    /// One section of a list: its kind and, for a second-order one, its `k`. Every section of a list
    /// is at the split's one corner, so a list holds no `g`.
    template <typename T>
    struct section {
        section_kind kind; ///< first or second order
        T            k;    ///< a second-order section's 1/Q; 0, and not read, for a first-order one
    };


    /// How many values of memory a channel a section of this kind takes: 1 or 2.
    constexpr std::size_t section_memory(section_kind kind) noexcept {
        return kind == section_kind::one_pole ? 1 : 2;
    }


    /// The order of the Butterworth one side of a split of `order` cascades: the order itself where it
    /// is odd, half of it where it is even.
    constexpr std::size_t split_prototype(std::size_t order) noexcept {
        return order % 2 != 0 ? order : order / 2;
    }


    /// How many times a side cascades that Butterworth: once for an odd order, twice for an even one
    /// (Linkwitz-Riley).
    constexpr std::size_t split_passes(std::size_t order) noexcept {
        return order % 2 != 0 ? 1 : 2;
    }


    /// Whether the high side is inverted so that low plus high is an all-pass: an even order whose
    /// half is odd, 2, 6, 10 and 14.
    constexpr bool split_inverts_high(std::size_t order) noexcept {
        return order % 2 == 0 && (order / 2) % 2 != 0;
    }


    /// How many sections one side of a split of `order` has.
    constexpr std::size_t split_section_count(std::size_t order) noexcept {
        const std::size_t prototype = split_prototype(order);
        return split_passes(order)
               * (butterworth_pairs(prototype)
                  + (butterworth_has_real_pole(prototype) ? std::size_t{1} : std::size_t{0}));
    }


    /// One side of a two-way split of `Order`, 1 to 16, in the order its sections run: each pass the
    /// Butterworth's first-order section first, where it has one, then its pairs in ascending Q. The
    /// low side takes each section's low node and the high side its high node; the two sides' first
    /// sections are the same section of the same input, so one frame of it serves both.
    template <typename T, std::size_t Order>
    constexpr std::array<section<T>, split_section_count(Order)> split_sections() noexcept {
        static_assert(Order >= 1 && Order <= max_order, "sketch: a split's order is 1 to 16");
        constexpr std::size_t                              prototype = split_prototype(Order);
        std::array<section<T>, split_section_count(Order)> list{};
        std::size_t                                        at = 0;
        for (std::size_t pass = 0; pass < split_passes(Order); ++pass) {
            if (butterworth_has_real_pole(prototype)) {
                list[at++] = {section_kind::one_pole, T{0}};
            }
            for (std::size_t i = 0; i < butterworth_pairs(prototype); ++i) {
                list[at++] = {section_kind::two_pole, butterworth_k<T>(prototype, i)};
            }
        }
        return list;
    }


    /// Whether pair `i` of the odd Butterworth of `order` is left in the all-pass its low and high
    /// sides sum to. That sum is `(1 + s^N) / B_N(s)`. The poles of `B_N` are at the angles `pi m / N`
    /// in the left half-plane, the numerator's roots at the odd multiples of `pi / N`: those on the
    /// left cancel the poles at odd m, the real pole among them, and leave the pairs at even m. Pair i,
    /// ascending in Q, is the j-th from the sharpest, j = pairs - 1 - i, at m = (N + 1) / 2 + j.
    constexpr bool allpass_keeps_pair(std::size_t order, std::size_t i) noexcept {
        const std::size_t j = butterworth_pairs(order) - 1 - i;
        return ((order + 1) / 2 + j) % 2 == 0;
    }


    /// How many sections the all-pass a split of `order` sums to has.
    constexpr std::size_t allpass_section_count(std::size_t order) noexcept {
        if (order % 2 == 0) {
            const std::size_t half = order / 2;
            return butterworth_pairs(half) + (butterworth_has_real_pole(half) ? std::size_t{1} : std::size_t{0});
        }
        std::size_t count = 0;
        for (std::size_t i = 0; i < butterworth_pairs(order); ++i) {
            count += allpass_keeps_pair(order, i) ? std::size_t{1} : std::size_t{0};
        }
        return count;
    }


    /// The all-pass the two sides of a split of `Order` sum to, the high side inverted where
    /// `split_inverts_high(Order)`: each section's all-pass node, in the order they run. An even
    /// order's is the Butterworth of half the order as all-passes, `B(-s) / B(s)`, the first-order one
    /// first where the half is odd. An odd order's is fewer: order 1 has none, its two sides summing
    /// to the input, and order 3 one section of Q 1.
    template <typename T, std::size_t Order>
    constexpr std::array<section<T>, allpass_section_count(Order)> allpass_sections() noexcept {
        static_assert(Order >= 1 && Order <= max_order, "sketch: a split's order is 1 to 16");
        std::array<section<T>, allpass_section_count(Order)> list{};
        std::size_t                                          at = 0;
        if constexpr (Order % 2 == 0) {
            constexpr std::size_t half = Order / 2;
            if (butterworth_has_real_pole(half)) {
                list[at++] = {section_kind::one_pole, T{0}};
            }
            for (std::size_t i = 0; i < butterworth_pairs(half); ++i) {
                list[at++] = {section_kind::two_pole, butterworth_k<T>(half, i)};
            }
        }
        else {
            for (std::size_t i = 0; i < butterworth_pairs(Order); ++i) {
                if (allpass_keeps_pair(Order, i)) {
                    list[at++] = {section_kind::two_pole, butterworth_k<T>(Order, i)};
                }
            }
        }
        return list;
    }


} // namespace sketch

#endif // SKETCH_NODES_H
