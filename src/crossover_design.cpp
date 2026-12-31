/// @file crossover_design.cpp
/// @brief The crossover's designer at the orders whose Butterworth is pairs of poles, 4, 8, 12 and 16, in
/// float and in double, and in float for Q4.27: the words of the crossovers at a spec's frequencies, and
/// the latency, the tails and the residue of the bands they make.
//
// Copyright 2026 Timothy Place
//
// How the numbers are made is src/crossover_design_parts.h's; here is what these orders' sides and
// all-passes run. The orders with a real pole are src/crossover_design_pole.cpp's, a unit of its own, so
// what these cost and link does not follow them.
//
// Everything is in one type R, the words' own where they float and float for Q4.27, each constant
// written in R, so the designers in float call the maths library in single precision alone and link no
// software double.
//
// Q4.27's is the float one over words W of the fixed kernel, each read as a number where it is used:
// a corner's tangent is rounded once to its word and everything after is of the words. Two things are
// the kernel's and not a float stage's. The exact tail is from a state's limit, 180 full scales, to a
// 1,024th of the sample's last bit. And where a float frame flushes, a fixed one rounds, so what holds
// a section off 0 is a few of a state's last bits, and the residue is the integer they can make of a
// band, 0 where that is under half of it.

#include "catenae/crossover_design.h"

#include <cstddef>
#include <cstdint>

#include "catenae/detail/crossover_kernel.h"
#include "catenae/expected.h"
#include "catenae/span.h"
#include "crossover_design_parts.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        /// The crossovers a design holds: `g` and the pairs' words, and the Butterworth's `k`, in W, and
        /// what is asked of them in R. A side is the pairs twice and an all-pass the pairs once.
        template <typename R, typename W>
        struct pairs_tree {
            static constexpr bool        k_pole  = false; ///< whether a word is a first-order section's
            static constexpr std::size_t k_first = 1;     ///< where the pairs' words begin

            span<const W> words;
            span<const W> ks;

            /// How many crossovers.
            std::size_t splits() const noexcept {
                return words.size() / each();
            }

            /// How many words each has.
            std::size_t each() const noexcept {
                return k_first + 2 * ks.size();
            }

            /// Crossover `s`'s `g`.
            R g(std::size_t s) const noexcept {
                return row_number(words[s * each()]);
            }

            /// The group delay of the bands' sum, the product of every crossover's all-pass.
            R delay(R t) const noexcept {
                R sum = R{0};
                for (std::size_t s = 0; s < splits(); ++s) {
                    sum += allpass_delay(g(s), t, ks);
                }
                return sum;
            }

            /// The same at Nyquist, the limit as t grows.
            R delay_at_nyquist() const noexcept {
                R sum = R{0};
                for (std::size_t s = 0; s < splits(); ++s) {
                    for (const W k : ks) {
                        sum += row_number(k) * g(s);
                    }
                }
                return sum;
            }

            /// Crossover `s` as a side of its split.
            void side(path_of<R, W>& path, std::size_t s, bool high) const noexcept {
                for (std::size_t j = 0; j < 2 * ks.size(); ++j) {
                    const std::size_t i = j % ks.size();
                    const R           k = row_number(ks[i]);
                    path.pass(*this, s, i, high ? node_mix<R>{R{1}, -k, R{-1}} : node_mix<R>{R{0}, R{0}, R{1}});
                }
            }

            /// Crossover `s` as its all-pass.
            void allpass(path_of<R, W>& path, std::size_t s) const noexcept {
                for (std::size_t i = 0; i < ks.size(); ++i) {
                    path.pass(*this, s, i, node_mix<R>{R{1}, R{-2} * row_number(ks[i]), R{0}});
                }
            }
        };

    } // namespace

    expected<svf_numbers, status> crossover_designed(span<const float> frequency, span<const float> ks,
                                                     span<float> words, span<crossover_section<float>> path) noexcept {
        return designed<pairs_tree<float, float>>(frequency, ks, words, path);
    }

    expected<svf_numbers, status> crossover_designed(span<const double> frequency, span<const double> ks,
                                                     span<double>                    words,
                                                     span<crossover_section<double>> path) noexcept {
        return designed<pairs_tree<double, double>>(frequency, ks, words, path);
    }

    expected<svf_numbers, status> crossover_designed(span<const float> frequency, span<const std::int32_t> ks,
                                                     span<std::int32_t>             words,
                                                     span<crossover_section<float>> path) noexcept {
        return designed<pairs_tree<float, std::int32_t>>(frequency, ks, words, path);
    }

} // namespace detail


CATENAE_END_NAMESPACE
