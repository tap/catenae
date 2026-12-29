/// @file crossover_kernel.h
/// @brief The crossover's tree: which section of which crossover a band passes and in what order,
/// one frame of one channel through it, and the words each crossover derives from its `g`.
//
// Copyright 2026 Timothy Place
//
// A range of crossovers is split at its middle one, the smaller half below it, by a two-way split
// (band_nodes.h's `split_sections`). The low side then passes the all-pass of each crossover above
// the middle one in the range, and the high side that of each below it, in ascending order, which
// are the crossovers the other side goes on to split at; and each side is split the same way
// (D'Appolito, "Active Realization of Multiway All-Pass Crossover Systems", J. Audio Eng. Soc.
// 35(4), 1987). So a band has passed every crossover once, as a side of its split or as the all-pass
// the two sides sum to. The two sides' first sections are one section of one input, so one frame of
// it serves both.
//
// Every index is a template argument, so a frame is straight-line code whose offsets are constants.
// The order the sections run in and the layout of the memory are what the crossover's bits and its
// state are, so both are promised (requirements/crossover.sdoc) and a change to either is one.

#ifndef CATENAE_DETAIL_CROSSOVER_KERNEL_H
#define CATENAE_DETAIL_CROSSOVER_KERNEL_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "catenae/compiler.h"
#include "catenae/detail/band_nodes.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/namespace.h"
#include "catenae/redesign.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The least and the most bands a crossover has.
    inline constexpr std::size_t k_crossover_min_bands = 2;
    inline constexpr std::size_t k_crossover_max_bands = 16;

    /// Whether the library has crossovers of `order`: Linkwitz-Riley of 24 and 48 dB an octave.
    constexpr bool crossover_has_order(std::size_t order) noexcept {
        return order == 4 || order == 8;
    }

    // --- The tree's shape ------------------------------------------------------------------------

    /// The middle crossover of the range `[lo, hi)`, the smaller half below it.
    constexpr std::size_t crossover_middle(std::size_t lo, std::size_t hi) noexcept {
        return lo + (hi - lo - 1) / 2;
    }

    /// How many sections a channel the tree over the crossovers `[lo, hi)` runs: at each split the
    /// shared first section and the rest of each side, and an all-pass for each other crossover of
    /// the range.
    constexpr std::size_t crossover_sections(std::size_t order, std::size_t lo, std::size_t hi) noexcept {
        if (lo == hi) {
            return 0;
        }
        const std::size_t mid = crossover_middle(lo, hi);
        return 2 * split_section_count(order) - 1 + allpass_section_count(order) * (hi - lo - 1)
               + crossover_sections(order, lo, mid) + crossover_sections(order, mid + 1, hi);
    }

    /// The most sections a band passes in that tree: a side of the split, the all-passes that side is
    /// given, and the longest path below it.
    constexpr std::size_t crossover_longest_path(std::size_t order, std::size_t lo, std::size_t hi) noexcept {
        if (lo == hi) {
            return 0;
        }
        const std::size_t mid     = crossover_middle(lo, hi);
        const std::size_t allpass = allpass_section_count(order);
        const std::size_t below   = allpass * (hi - mid - 1) + crossover_longest_path(order, lo, mid);
        const std::size_t above   = allpass * (mid - lo) + crossover_longest_path(order, mid + 1, hi);
        return split_section_count(order) + (below < above ? above : below);
    }

    // --- A crossover's words ---------------------------------------------------------------------

    /// How many pairs of poles the Butterworth of a split of `order` has, each run twice a side.
    constexpr std::size_t crossover_pairs(std::size_t order) noexcept {
        return split_prototype(order) / 2;
    }

    /// The `k` of each of them, the sharpest last.
    template <typename T, std::size_t Order>
    constexpr std::array<T, crossover_pairs(Order)> crossover_ks_of() noexcept {
        std::array<T, crossover_pairs(Order)> ks{};
        std::size_t                           i = 0;
        for (T& k : ks) {
            k = butterworth_k<T>(split_prototype(Order), i);
            ++i;
        }
        return ks;
    }

    template <typename T, std::size_t Order>
    inline constexpr std::array<T, crossover_pairs(Order)> k_crossover_ks = crossover_ks_of<T, Order>();

    /// The largest `g` a design in T holds: the tangent halfway from its highest corner to the next T
    /// above it. A step of T there moves the tangent by some 50 of its last bits, so the highest
    /// corner's `g` is taken whether a maths library's tangent or `svf_fit_g` made it, and the next
    /// T's is not.
    template <typename T>
    inline constexpr T k_crossover_g_high =
        static_cast<T>(std::is_same<T, float>::value ? 31.82059376782597 : 31.820515953774018);

    /// Whether `g` is a crossover's above one whose `g` is `below` (0 for the lowest), its words into
    /// `words`: `g`, then each pair's `a1` and `a2`. It is where it is finite, at least `lowest` and
    /// at most the highest corner's, above `below`, and every pair is damped as its row asks.
    template <typename T>
    constexpr bool crossover_accepted(T g, T below, T lowest, const T* ks, std::size_t pairs, T* words) noexcept {
        if (!svf_finite(g) || g < lowest || g > k_crossover_g_high<T> || !(below < g)) {
            return false;
        }
        words[0] = g;
        for (std::size_t i = 0; i < pairs; ++i) {
            const svf_pair<T> derived = svf_derived(g, ks[i]);
            words[1 + 2 * i]          = derived[0];
            words[2 + 2 * i]          = derived[1];
            if (!svf_damped(g, ks[i], derived[0], derived[1])) {
                return false;
            }
        }
        return true;
    }

    /// What the tails and the residue take from one section of a band's path
    /// (src/crossover_design.cpp). The designer's caller holds the longest path's of them, so the
    /// designer's stack is its own shape's.
    template <typename R>
    struct crossover_section {
        R decay; ///< nepers a frame, of the slower pole
        R rho;   ///< exp(-decay)
        R away;  ///< 1 - rho, with no subtraction
        R kappa; ///< the condition of the transition's eigenvectors
        R skew;  ///< the transition's element above the diagonal in Schur's form
        R b;     ///< what a frame of input adds to the states, its norm
        R c;     ///< what the states give the output, its norm
        R d;     ///< what the input gives the output
        R most;  ///< a bound on its response's magnitude
        R slope; ///< a bound on its response's derivative in frequency
        R held;  ///< what its flushed values can hold its node at, with no input
    };

    /// Whether two arrays of words are the same bits: an integer copy of each and a compare, with no
    /// call of the C library, since every call of a stage that ramps asks it.
    template <typename T, std::size_t N>
    inline bool same_words(const std::array<T, N>& a, const std::array<T, N>& b) noexcept {
        using bits_type = std::conditional_t<sizeof(T) == sizeof(std::uint32_t), std::uint32_t, std::uint64_t>;
        static_assert(sizeof(T) == sizeof(bits_type), "catenae: a word is 32 or 64 bits");
        bits_type differing = 0;
        for (std::size_t i = 0; i < N; ++i) {
            bits_type x{};
            bits_type y{};
            std::memcpy(&x, &a[i], sizeof(T));
            std::memcpy(&y, &b[i], sizeof(T));
            differing |= x ^ y;
        }
        return differing == 0;
    }

    // --- The tree --------------------------------------------------------------------------------

    /// The tree of `Bands` bands at `Order` in T: its words, its memory, one frame of one channel and
    /// the resting loop.
    template <typename T, std::size_t Bands, std::size_t Order>
    struct crossover_kernel {
        static constexpr std::size_t k_splits   = Bands - 1;                              ///< how many crossovers
        static constexpr std::size_t k_pairs    = crossover_pairs(Order);                 ///< the Butterworth's pairs
        static constexpr std::size_t k_side     = split_section_count(Order);             ///< sections a side
        static constexpr std::size_t k_allpass  = allpass_section_count(Order);           ///< sections an all-pass
        static constexpr std::size_t k_sections = crossover_sections(Order, 0, k_splits); ///< a channel's

        using split_words = std::array<T, 1 + 2 * k_pairs>;    ///< `g`, then each pair's `a1` and `a2`
        using words_type  = std::array<split_words, k_splits>; ///< every crossover's, ascending
        using memory_type = std::array<T, 2 * k_sections>;     ///< one channel's, two values a section
        using gs_type     = std::array<T, k_splits>;           ///< every crossover's `g`

        static_assert(!crossover_has_order(Order)
                          || (split_section_count(Order) == 2 * crossover_pairs(Order)
                              && allpass_section_count(Order) == crossover_pairs(Order)),
                      "catenae: this tree's sides are its Butterworth's pairs twice, its all-pass those pairs once");

        /// A crossover's words from its `g`: one division and two products a pair.
        static constexpr split_words derive(T g) noexcept {
            split_words words{};
            words[0] = g;
            for (std::size_t i = 0; i < k_pairs; ++i) {
                const svf_pair<T> derived = svf_derived(g, k_crossover_ks<T, Order>[i]);
                words[1 + 2 * i]          = derived[0];
                words[2 + 2 * i]          = derived[1];
            }
            return words;
        }

        /// One frame of the section of pair I on `x`, its memory the two values at `at`.
        template <std::size_t I>
        static CATENAE_ALWAYS_INLINE two_pole_nodes<T> tick(const split_words& w, T* at, T x) noexcept {
            constexpr T             k     = k_crossover_ks<T, Order>[I];
            svf_pair<T>             ic    = {at[0], at[1]};
            const two_pole_nodes<T> nodes = two_pole_tick(w[0], k, svf_pair<T>{w[1 + 2 * I], w[2 + 2 * I]}, ic, x);
            at[0]                         = ic[0];
            at[1]                         = ic[1];
            return nodes;
        }

        /// A side's sections from J on, the low side taking each one's low node and the high side its
        /// high one; `at` is the memory of section J.
        template <bool High, std::size_t J>
        static CATENAE_ALWAYS_INLINE T side_from(const split_words& w, T* at, T x) noexcept {
            if constexpr (J >= k_side) {
                static_cast<void>(w);
                static_cast<void>(at);
                return x;
            }
            else {
                const two_pole_nodes<T> nodes = tick<J % k_pairs>(w, at, x);
                return side_from<High, J + 1>(w, at + 2, High ? nodes.high : nodes.low);
            }
        }

        /// A crossover's all-pass from its section A on; `at` is the memory of section A.
        template <std::size_t A>
        static CATENAE_ALWAYS_INLINE T allpass_from(const split_words& w, T* at, T x) noexcept {
            if constexpr (A >= k_allpass) {
                static_cast<void>(w);
                static_cast<void>(at);
                return x;
            }
            else {
                constexpr T k = k_crossover_ks<T, Order>[A];
                return allpass_from<A + 1>(w, at + 2, two_pole_allpass(k, x, tick<A>(w, at, x)));
            }
        }

        /// The all-passes of the crossovers `[From, To)`, in ascending order, their memory at `at`.
        template <std::size_t From, std::size_t To>
        static CATENAE_ALWAYS_INLINE T allpasses(const words_type& w, T* at, T x) noexcept {
            if constexpr (From >= To) {
                static_cast<void>(w);
                static_cast<void>(at);
                return x;
            }
            else {
                return allpasses<From + 1, To>(w, at + 2 * k_allpass, allpass_from<0>(w[From], at, x));
            }
        }

        /// The tree over the crossovers `[Lo, Hi)` on `x`: the bands Lo to Hi, band b written to
        /// `out[b * stride]`. Its memory at `at` is the split's first section, the low side's others,
        /// the high side's others, the low side's all-passes, the high side's, the tree of the low
        /// side and the tree of the high one.
        template <std::size_t Lo, std::size_t Hi>
        static CATENAE_ALWAYS_INLINE void node(const words_type& w, T* at, T x, T* out, std::size_t stride) noexcept {
            if constexpr (Lo >= Hi) {
                static_cast<void>(w);
                static_cast<void>(at);
                out[Lo * stride] = x;
            }
            else {
                constexpr std::size_t mid    = crossover_middle(Lo, Hi);
                constexpr std::size_t inside = 2 * crossover_sections(Order, Lo, mid); // a constant, not a call a frame
                T* const              lows   = at + 2;
                T* const              highs  = lows + 2 * (k_side - 1);
                T* const              above  = highs + 2 * (k_side - 1);
                T* const              below  = above + 2 * k_allpass * (Hi - mid - 1);
                T* const              left   = below + 2 * k_allpass * (mid - Lo);
                T* const              right  = left + inside;
                const two_pole_nodes<T> shared = tick<0>(w[mid], at, x);
                const T low  = allpasses<mid + 1, Hi>(w, above, side_from<false, 1>(w[mid], lows, shared.low));
                const T high = allpasses<Lo, mid>(w, below, side_from<true, 1>(w[mid], highs, shared.high));
                node<Lo, mid>(w, left, low, out, stride);
                node<mid + 1, Hi>(w, right, high, out, stride);
            }
        }

        /// One frame of one channel: the input `x` to the Bands bands at `out[b * stride]`.
        static CATENAE_ALWAYS_INLINE void frame(const words_type& w, memory_type& ic, T x, T* out,
                                                std::size_t stride) noexcept {
            node<0, k_splits>(w, ic.data(), x, out, stride);
        }

        /// `frames` frames of Ch channels at rest, a channel at a time: the words and that channel's
        /// memory are locals over those frames, which a store through `out` cannot reach. A function
        /// of each form, out of line, which a compiler may copy: inlined into `run` it costs a
        /// Cortex-M up to 69 % more in a chain.
        template <std::size_t Ch, redesign Form>
        static CATENAE_NOINLINE void rest(const words_type& words, std::array<memory_type, Ch>& ic, const T* in, T* out,
                                          std::size_t frames) noexcept {
            const words_type w = words;
            for (std::size_t c = 0; c < Ch; ++c) {
                memory_type m    = ic[c];
                const T*    from = in + c;
                T*          to   = out + c;
                for (std::size_t f = 0; f < frames; ++f) {
                    frame(w, m, *from, to, Ch);
                    from += Ch;
                    to += Bands * Ch;
                }
                ic[c] = m;
            }
        }
    };

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_CROSSOVER_KERNEL_H
