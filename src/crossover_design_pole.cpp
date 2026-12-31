/// @file crossover_design_pole.cpp
/// @brief The crossover's designer at the orders whose Butterworth has a real pole, every odd order and 2,
/// 6, 10 and 14, in float and in double.
//
// Copyright 2026 Timothy Place
//
// How the numbers are made is src/crossover_design_parts.h's; here are a first-order section's, and what
// these orders' sides and all-passes run, by crossover_kernel.h's lists. Each designer works in its own
// type, every constant written in it, so the float one links no software double.

#include <cmath>
#include <cstddef>

#include "catenae/crossover_design.h"
#include "catenae/detail/crossover_kernel.h"
#include "catenae/expected.h"
#include "catenae/span.h"
#include "crossover_design_parts.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        /// A first-order section's numbers in `numbers_of`'s terms, `mix` of its input and of its low
        /// node. Its state moves as `s' = (1 - 2 G) s + 2 G x`, so its pole is (1 - g) / (1 + g), 1 less
        /// its magnitude `2 min(g, 1) / (1 + g)`; its low node is `G x + (1 - G) s`, and `1 - G` is `1 /
        /// (1 + g)`. Its transition is a number: its condition is 1 and it has no skew. Its response is
        /// at most 1, and the derivative of its all-pass's at most 1 / g + g, a side's half of that.
        template <typename R>
        crossover_section<R> pole_numbers_of(R g, R derived, const node_mix<R>& mix) noexcept {
            const R away  = smaller(R{2} * smaller(g, R{1}) / (R{1} + g), k_margin_cap<R>);
            const R decay = -std::log1p(-away);
            return {decay,
                    std::exp(-decay),
                    away,
                    R{1},
                    R{0},
                    R{2} * derived,
                    magnitude(mix.m1) / (R{1} + g),
                    magnitude(mix.m0 + mix.m1 * derived),
                    R{1},
                    R{1} / g + g,
                    R{0}};
        }

        /// What a first-order section's node can be held at with no input, as `held_of`. A frame's four
        /// results, `x - s`, `G (x - s)`, `v + s` and `low + v`, each lose at most the smallest normal
        /// value, so a frame moves the state by at most six of them, summed through its pole and taken
        /// twice; the low node adds at most three and the node formed from it two.
        template <typename R>
        R pole_held_of(R g, const crossover_section<R>& n, const node_mix<R>& mix, R& least) noexcept {
            const R level = static_cast<R>(6) / n.away;
            const R low   = R{2} * level / (R{1} + g) + static_cast<R>(3);
            least         = smaller(least, level);
            return magnitude(mix.m1) * low + R{2};
        }

        /// The crossovers a design holds: their words, `g`, G and each `k`'s `a1` and `a2`, the order's `k`
        /// and what is asked of them.
        template <typename R>
        struct pole_tree {
            static constexpr bool        k_pole  = true; ///< whether a word is a first-order section's
            static constexpr std::size_t k_first = 2;    ///< where the second-order sections' words begin

            span<const R> words;
            span<const R> ks;
            std::size_t   order;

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
                return words[s * each()];
            }

            /// The group delay of the bands' sum, the product of every crossover's all-pass, of which a
            /// first-order section's is `g (1 + t^2) / (g^2 + t^2)`.
            R delay(R t) const noexcept {
                R sum = R{0};
                for (std::size_t s = 0; s < splits(); ++s) {
                    const R at = g(s);
                    for (std::size_t a = 0; a < allpass_section_count(order); ++a) {
                        const crossover_part part = crossover_allpass_part(order, a);
                        sum += part.one_pole ? at * (R{1} + t * t) / (at * at + t * t)
                                             : allpass_delay(at, t, ks.subspan(part.k, 1));
                    }
                }
                return sum;
            }

            /// The same at Nyquist, the limit as t grows.
            R delay_at_nyquist() const noexcept {
                R sum = R{0};
                for (std::size_t s = 0; s < splits(); ++s) {
                    for (std::size_t a = 0; a < allpass_section_count(order); ++a) {
                        const crossover_part part = crossover_allpass_part(order, a);
                        sum += part.one_pole ? g(s) : ks[part.k] * g(s);
                    }
                }
                return sum;
            }

            /// The first-order section of the crossover whose words are `of`, whose node is `mix`.
            static void pass(path_of<R, R>& path, const R* of, const node_mix<R>& mix) noexcept {
                crossover_section<R>& here = path.storage[path.count];
                here                       = pole_numbers_of(of[0], of[1], mix);
                here.held                  = pole_held_of(of[0], here, mix, path.least);
                ++path.count;
            }

            /// Crossover `s` as a side of its split.
            void side(path_of<R, R>& path, std::size_t s, bool high) const noexcept {
                const R* const of = &words[s * each()];
                for (std::size_t j = 0; j < split_section_count(order); ++j) {
                    const crossover_part part = crossover_side_part(order, j);
                    if (part.one_pole) {
                        pass(path, of, high ? node_mix<R>{R{1}, R{-1}, R{0}} : node_mix<R>{R{0}, R{1}, R{0}});
                    }
                    else {
                        const R k = ks[part.k];
                        path.pass(*this, s, part.k,
                                  high ? node_mix<R>{R{1}, -k, R{-1}} : node_mix<R>{R{0}, R{0}, R{1}});
                    }
                }
            }

            /// Crossover `s` as its all-pass.
            void allpass(path_of<R, R>& path, std::size_t s) const noexcept {
                const R* const of = &words[s * each()];
                for (std::size_t a = 0; a < allpass_section_count(order); ++a) {
                    const crossover_part part = crossover_allpass_part(order, a);
                    if (part.one_pole) {
                        pass(path, of, node_mix<R>{R{-1}, R{2}, R{0}});
                    }
                    else {
                        path.pass(*this, s, part.k, node_mix<R>{R{1}, R{-2} * ks[part.k], R{0}});
                    }
                }
            }
        };

    } // namespace

    expected<svf_numbers, status> crossover_designed_with_pole(std::size_t order, span<const float> frequency,
                                                               span<const float> ks, span<float> words,
                                                               span<crossover_section<float>> path) noexcept {
        return designed<pole_tree<float>>(frequency, ks, words, path, order);
    }

    expected<svf_numbers, status> crossover_designed_with_pole(std::size_t order, span<const double> frequency,
                                                               span<const double> ks, span<double> words,
                                                               span<crossover_section<double>> path) noexcept {
        return designed<pole_tree<double>>(frequency, ks, words, path, order);
    }

} // namespace detail


CATENAE_END_NAMESPACE
