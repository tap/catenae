// Copyright 2026 Timothy Place

/// @file kernel.h
/// @brief The crossover in Q4.27 as a stage of the library would hold it: catenae's
/// `detail::crossover_kernel` transposed over the fixed kernel, one frame through the tree, the resting
/// loop, the ramp and the sum.
///
/// Throwaway (docs/sketches/crossover_fixed). Over `catenae/detail/svf_kernel.h`'s own `svf_advance`,
/// `svf_sum`, `svf_derived`, `svf_newton`, `svf_ramp_step` and `band_nodes.h`'s lists; what is new is the
/// three nodes formed from an advance and the tree's walk, which is the float kernel's own.

#ifndef CATENAE_SKETCH_CROSSOVER_FIXED_KERNEL_H
#define CATENAE_SKETCH_CROSSOVER_FIXED_KERNEL_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/compiler.h"
#include "catenae/detail/crossover_kernel.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/shift.h"

#ifndef SKETCH_PLAIN_NODES
#define SKETCH_PLAIN_NODES 0
#endif

namespace sketch {

    namespace d = catenae::detail;

    using word   = std::int32_t;
    using sample = std::int32_t;
    using value  = std::int64_t;

    inline constexpr int   k_below = 24;                            ///< what a state holds below a sample's last bit
    inline constexpr value k_joint = d::k_svf_joint_limit<value>;   ///< 64 of the format's full scales

    /// The k words of an order: each pair's 1/Q, a constant, rounded once to Q5.26.
    template <std::size_t Order>
    constexpr std::array<word, d::crossover_pairs(Order)> ks_of() noexcept {
        std::array<word, d::crossover_pairs(Order)> ks{};
        for (std::size_t i = 0; i < ks.size(); ++i) {
            ks[i] = static_cast<word>(d::butterworth_k<double>(d::split_prototype(Order), i) * 67108864.0 + 0.5);
        }
        return ks;
    }

    template <std::size_t Order>
    inline constexpr std::array<word, d::crossover_pairs(Order)> k_ks = ks_of<Order>();

    constexpr value held(value x) noexcept {
        return x > k_joint ? k_joint : (x < -k_joint ? -k_joint : x);
    }

    /// v0 less `by` times v1, and less v2 where the node is the high-pass, rounded once and held to the joint.
    template <bool High>
    CATENAE_ALWAYS_INLINE value less(value v0, word by, const d::svf_nodes<value>& v) noexcept {
        d::svf_sum sum{0, 0};
        sum.add(-by, v.v1);
#if SKETCH_PLAIN_NODES
        // The same bits while neither difference leaves the word, for its cost alone (cost.cpp).
        return held(v0 - (High ? v.v2 : value{0}) + sum.rounded(26));
#else
        sum.add_row_one(v0);
        if constexpr (High) {
            sum.add_row_one(-v.v2);
        }
        return sum.rounded(26, -k_joint, k_joint);
#endif
    }

    /// The tree of `Bands` bands at `Order`: catenae's `crossover_kernel`, in fixed point.
    template <std::size_t Bands, std::size_t Order>
    struct tree {
        using shape = d::crossover_kernel<double, Bands, Order>; ///< for its counts alone

        static constexpr std::size_t k_splits  = Bands - 1;
        static constexpr std::size_t k_pairs   = shape::k_pairs;
        static constexpr std::size_t k_side    = shape::k_side;
        static constexpr std::size_t k_allpass = shape::k_allpass;

        using split_words = std::array<word, 1 + 2 * k_pairs>;
        using words_type  = std::array<split_words, k_splits>;
        using memory_type = std::array<value, 2 * shape::k_sections>;
        using gs_type     = std::array<word, k_splits>;

        static constexpr split_words derive(word g) noexcept {
            split_words words{};
            words[0] = g;
            for (std::size_t i = 0; i < k_pairs; ++i) {
                const d::svf_pair<word> derived = d::svf_derived(g, k_ks<Order>[i]);
                words[1 + 2 * i]                = derived[0];
                words[2 + 2 * i]                = derived[1];
            }
            return words;
        }

        template <std::size_t I>
        static CATENAE_ALWAYS_INLINE d::svf_nodes<value> tick(const split_words& w, value* at, value x) noexcept {
            d::svf_pair<value>        ic    = {at[0], at[1]};
            const d::svf_nodes<value> nodes = d::svf_advance(w[0], {w[1 + 2 * I], w[2 + 2 * I]}, ic, x);
            at[0]                           = ic[0];
            at[1]                           = ic[1];
            return nodes;
        }

        template <bool High, std::size_t J>
        static CATENAE_ALWAYS_INLINE value side_from(const split_words& w, value* at, value x) noexcept {
            if constexpr (J >= k_side) {
                return x;
            }
            else {
                const d::svf_nodes<value> v = tick<J % k_pairs>(w, at, x);
                return side_from<High, J + 1>(w, at + 2,
                                              High ? less<true>(x, k_ks<Order>[J % k_pairs], v) : held(v.v2));
            }
        }

        template <std::size_t A>
        static CATENAE_ALWAYS_INLINE value allpass_from(const split_words& w, value* at, value x) noexcept {
            if constexpr (A >= k_allpass) {
                return x;
            }
            else {
                return allpass_from<A + 1>(w, at + 2, less<false>(x, 2 * k_ks<Order>[A], tick<A>(w, at, x)));
            }
        }

        template <std::size_t From, std::size_t To>
        static CATENAE_ALWAYS_INLINE value allpasses(const words_type& w, value* at, value x) noexcept {
            if constexpr (From >= To) {
                return x;
            }
            else {
                return allpasses<From + 1, To>(w, at + 2 * k_allpass, allpass_from<0>(w[From], at, x));
            }
        }

        template <std::size_t Lo, std::size_t Hi>
        static CATENAE_ALWAYS_INLINE void node(const words_type& w, value* at, value x, sample* out,
                                               std::size_t stride) noexcept {
            if constexpr (Lo >= Hi) {
                const value y    = catenae::shift_right(x + (value{1} << (k_below - 1)), k_below);
                out[Lo * stride] = static_cast<sample>(y > std::numeric_limits<sample>::max()
                                                           ? std::numeric_limits<sample>::max()
                                                           : (y < std::numeric_limits<sample>::min()
                                                                  ? std::numeric_limits<sample>::min()
                                                                  : y));
            }
            else {
                constexpr std::size_t     mid    = d::crossover_middle(Lo, Hi);
                constexpr std::size_t     inside = 2 * d::crossover_sections(Order, Lo, mid);
                value* const              lows   = at + 2;
                value* const              highs  = lows + 2 * (k_side - 1);
                value* const              above  = highs + 2 * (k_side - 1);
                value* const              below  = above + 2 * k_allpass * (Hi - mid - 1);
                value* const              left   = below + 2 * k_allpass * (mid - Lo);
                value* const              right  = left + inside;
                const d::svf_nodes<value> shared = tick<0>(w[mid], at, x);
                const value               low =
                    allpasses<mid + 1, Hi>(w, above, side_from<false, 1>(w[mid], lows, held(shared.v2)));
                const value high = allpasses<Lo, mid>(
                    w, below, side_from<true, 1>(w[mid], highs, less<true>(x, k_ks<Order>[0], shared)));
                node<Lo, mid>(w, left, low, out, stride);
                node<mid + 1, Hi>(w, right, high, out, stride);
            }
        }

        static CATENAE_ALWAYS_INLINE void frame(const words_type& w, memory_type& ic, sample x, sample* out,
                                                std::size_t stride) noexcept {
            node<0, k_splits>(w, ic.data(), catenae::shift_left(static_cast<value>(x), k_below), out, stride);
        }

        template <std::size_t Ch>
        static CATENAE_NOINLINE void rest(const words_type& words, std::array<memory_type, Ch>& ic, const sample* in,
                                          sample* out, std::size_t frames) noexcept {
            const words_type w = words;
            for (std::size_t c = 0; c < Ch; ++c) {
                memory_type   m    = ic[c];
                const sample* from = in + c;
                sample*       to   = out + c;
                for (std::size_t f = 0; f < frames; ++f) {
                    frame(w, m, *from, to, Ch);
                    from += Ch;
                    to += Bands * Ch;
                }
                ic[c] = m;
            }
        }
    };

    /// The moving form over that tree; `Quotient` forms a ramp's `a1` by the quotient each frame, where the
    /// kernel's law follows the frame before's by two Newton steps.
    template <std::size_t Ch, std::size_t Bands, std::size_t Order, bool Quotient = false>
    struct moving {
        using kernel = tree<Bands, Order>;

        struct state {
            typename kernel::words_type                          ran;       ///< the words the last frame ran
            typename kernel::gs_type                             goal;      ///< where each `g` is, or is going
            std::array<std::int64_t, Bands - 1>                  step;      ///< a frame's change, 30 fraction bits
            std::uint32_t                                        remaining; ///< frames of ramp left
            std::array<typename kernel::memory_type, Ch>         ic;
        };

        typename kernel::words_type words;
        std::uint32_t               ramp;

        static constexpr moving of(const typename kernel::gs_type& g, std::uint32_t ramp) noexcept {
            moving out{};
            for (std::size_t s = 0; s < g.size(); ++s) {
                out.words[s] = kernel::derive(g[s]);
            }
            out.ramp = ramp;
            return out;
        }

        void reset(state& st) const noexcept {
            st     = {};
            st.ran = words;
            for (std::size_t s = 0; s < words.size(); ++s) {
                st.goal[s] = words[s][0];
            }
        }

        static word g_at(const state& st, std::size_t s) noexcept {
            return static_cast<word>(st.goal[s]
                                     - catenae::shift_right(st.step[s] * static_cast<value>(st.remaining), 30));
        }

        void start(state& st) const noexcept {
            for (std::size_t s = 0; s < words.size(); ++s) {
                const word now = g_at(st, s);
                st.goal[s]     = words[s][0];
                st.step[s]     = ramp == 0 ? 0 : d::svf_ramp_step(now, st.goal[s], ramp);
            }
            st.remaining = ramp;
        }

        /// The next ramping frame's words, from the ones the last frame ran.
        static void follow(state& st) noexcept {
            for (std::size_t s = 0; s < st.ran.size(); ++s) {
                typename kernel::split_words& w = st.ran[s];
                const word                    g = g_at(st, s);
                for (std::size_t i = 0; i < kernel::k_pairs; ++i) {
                    const word          k      = k_ks<Order>[i];
                    const std::uint64_t to     = d::svf_divisor(g, k);
                    const std::uint64_t before = d::svf_divisor(w[0], k);
                    const std::uint64_t moved  = to > before ? to - before : before - to;
                    std::uint32_t       a1     = 0;
                    if (!Quotient && moved <= (before >> 8u)) {
                        a1 = d::svf_newton(d::svf_newton(static_cast<std::uint32_t>(w[1 + 2 * i]), to), to);
                    }
                    else {
                        a1 = d::svf_reciprocal(to);
                    }
                    w[1 + 2 * i] = static_cast<word>(a1);
                    w[2 + 2 * i] = d::svf_a2(g, a1);
                }
                w[0] = g;
            }
        }

        void run(state& st, const sample* in, sample* out, std::size_t frames) const noexcept {
            if (frames == 0) {
                return;
            }
            bool differs = false;
            for (std::size_t s = 0; s < words.size(); ++s) {
                differs = differs || st.goal[s] != words[s][0];
            }
            if (differs) {
                start(st);
            }
            std::size_t f = 0;
            for (; f < frames && st.remaining > 1; ++f) {
                --st.remaining;
                follow(st);
                const typename kernel::words_type w = st.ran;
                for (std::size_t c = 0; c < Ch; ++c) {
                    kernel::frame(w, st.ic[c], in[f * Ch + c], out + f * Bands * Ch + c, Ch);
                }
            }
            if (f < frames) {
                st.remaining = 0;
                st.ran       = words;
                kernel::template rest<Ch>(words, st.ic, in + f * Ch, out + f * Bands * Ch, frames - f);
            }
        }
    };

    /// The bands' sum: exact, saturated once.
    template <std::size_t Ch, std::size_t Bands>
    CATENAE_ALWAYS_INLINE void sum_bands(const sample* in, sample* out, std::size_t frames) noexcept {
        for (std::size_t f = 0; f < frames; ++f) {
            for (std::size_t c = 0; c < Ch; ++c) {
                value sum = 0;
                for (std::size_t b = 0; b < Bands; ++b) {
                    sum += in[(f * Bands + b) * Ch + c];
                }
                out[f * Ch + c] = static_cast<sample>(
                    sum > std::numeric_limits<sample>::max()
                        ? std::numeric_limits<sample>::max()
                        : (sum < std::numeric_limits<sample>::min() ? std::numeric_limits<sample>::min() : sum));
            }
        }
    }

} // namespace sketch

#endif // CATENAE_SKETCH_CROSSOVER_FIXED_KERNEL_H
