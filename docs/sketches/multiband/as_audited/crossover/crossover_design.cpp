// Copyright 2026 Timothy Place

/// @file crossover_design.cpp
/// @brief The numbers a crossover reports, from the words it holds, in `float` and in `double`.
///
/// Throwaway (docs/sketches/multiband). Compiled into the sketch's library with contraction off, as
/// the library's designers are. The latency is from the all-passes' closed forms. The tails and the
/// residue are bounds over each band's path, a cascade of the sections that band passes, written from
/// the state-variable filter's own (src/svf_design.cpp's `numbers_of`, `growth`, `tail_for` and
/// `section_held`, private there), with a section's row replaced by the mix its node is and a
/// first-order section's numbers added in the same terms. The filter's own bounds are for four
/// sections at most. A band here passes up to 76, and they are changed in three places, since
/// a product with a factor a section passes `float`'s largest value (crossover/README.md):
///
///   - the powers of a section's transition A. With A in Schur's form, its poles' larger magnitude
///     rho and the element above the diagonal t, |A^n| <= rho^n + n t rho^(n - 1). For this kernel t is
///     exact and small: 2 h where the poles are complex, 4 a2 where they are real, both of the order of
///     g, where the filter's designer takes sqrt(2);
///   - `growth` carries what the sections before a section feed it to a scale of its own, taken down
///     by 2^40 whenever it passes that, so a product of many sections does not overflow;
///   - what a section's flushed values can be at the band's output is taken through the rest of the
///     path at once, and not a section at a time: see `gain_of`.

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

#include "catenae/detail/svf_kernel.h"
#include "sketch/crossover.h"

namespace sketch {

    namespace detail {

        namespace {

            template <typename R>
            constexpr R k_half_ln_two = static_cast<R>(0.34657359027997264);

            /// 120 dB, in nepers: the practical tail's span.
            template <typename R>
            constexpr R k_practical_nepers = static_cast<R>(13.815510557964274);

            /// The logarithm of R's largest finite value over its smallest normal one.
            template <typename R>
            constexpr R k_range_nepers = std::numeric_limits<R>::digits == 24 ? static_cast<R>(176.05938380262145)
                                                                              : static_cast<R>(1418.1791314256482);

            /// The most a frame may be taken to remove of a pole's margin, 1 - 2^-20.
            template <typename R>
            constexpr R k_margin_cap = static_cast<R>(0.9999990463256836);

            template <typename R>
            constexpr R k_pi = static_cast<R>(3.141592653589793238462643383279502884);

            /// What `growth` takes its scale down by, 2^-40, and the logarithm of 2^40.
            template <typename R>
            constexpr R k_step_down = static_cast<R>(9.094947017729282e-13);
            template <typename R>
            constexpr R k_step_nepers = static_cast<R>(27.725887222397812);

            /// The condition past which a section's eigenvectors are taken as coincident.
            template <typename R>
            constexpr R k_kappa_cap = static_cast<R>(1e6);

            /// The passes the tail's recurrence may take.
            constexpr int k_tail_passes = 64;

            /// The most sections a side of a split has at any order, or its all-pass.
            constexpr std::size_t most_sections(bool side) noexcept {
                std::size_t most = 0;
                for (std::size_t order = 1; order <= max_order; ++order) {
                    for (const bool paired : {false, true}) {
                        const std::size_t n = side ? side_count(order, paired) : allpass_count(order);
                        most                = n > most ? n : most;
                    }
                }
                return most;
            }

            /// The most sections a band passes: every crossover once, as a side of its split at each of
            /// the tree's levels, four at 16 bands, and as its all-pass at the others.
            constexpr std::size_t k_tree_levels = 4;
            constexpr std::size_t k_path_sections =
                k_tree_levels * most_sections(true) + (crossover_max_bands - 1 - k_tree_levels) * most_sections(false);
            static_assert(k_path_sections == 76, "what this file's comment says a band passes");
            static_assert(crossover_max_bands <= (std::size_t{1} << k_tree_levels),
                          "the tree's levels cover its bands");

            template <typename R>
            constexpr R magnitude(R x) noexcept {
                return x < R{0} ? -x : x;
            }

            template <typename R>
            constexpr R smaller(R a, R b) noexcept {
                return b < a ? b : a;
            }

            template <typename R>
            constexpr R larger(R a, R b) noexcept {
                return a < b ? b : a;
            }

            /// What a node of a section is of its frame, as the kernel's mix: of the input, of v1 and of
            /// v2 for a second-order section; of the input and of the low node for a first-order one.
            template <typename R>
            struct node_mix {
                R m0;
                R m1;
                R m2;
            };

            /// What the tails and the residue take from a section's words: src/svf_design.cpp's, and
            /// three of this file's.
            template <typename R>
            struct section_numbers {
                R decay; ///< nepers a frame, of the slower pole
                R rho;   ///< exp(-decay)
                R away;  ///< 1 - rho, with no subtraction
                R kappa; ///< the condition of the transition's eigenvectors
                R skew;  ///< the transition's element above the diagonal in Schur's form
                R b;     ///< what a frame of input adds to the states, its norm
                R c;     ///< what the states give the output, its norm
                R d;     ///< what the input gives the output
                R most;  ///< the largest magnitude of its response, a bound
                R slope; ///< the largest magnitude of its response's derivative in frequency, a bound
                R held;  ///< what its flushed values can hold its node at, with no input
            };

            /// The most the powers of a section's transition sum to.
            template <typename R>
            R total_of(R kappa, R skew, R away) noexcept {
                return smaller(kappa / away, (R{1} + skew / away) / away);
            }

            /// What a second-order section's node can be held at under flush-to-zero, in units of the
            /// smallest normal value, with no input: src/svf_design.cpp's `section_held`, its row's mixes
            /// the node's. `least` takes the least of the sections' levels.
            template <typename R>
            R pair_held(R g, const pair<R>& derived, const section_numbers<R>& n, const node_mix<R>& mix,
                        R& least) noexcept {
                const R ic2   = static_cast<R>(6) * g + static_cast<R>(5);
                const R level = total_of(n.kappa, n.skew, n.away) * std::sqrt(static_cast<R>(49) + ic2 * ic2);
                const R state = R{2} * level;
                const R v1    = (derived[0] + derived[1]) * state + static_cast<R>(3);
                const R v2    = state + g * v1 + R{2};
                least         = smaller(least, level);
                return magnitude(mix.m1) * v1 + magnitude(mix.m2) * v2 + static_cast<R>(5);
            }

            /// The same for a first-order section. A frame's four results, `x - s`, `G (x - s)`,
            /// `v + s` and `low + v`, each lose at most the smallest normal value t, so a frame adds at
            /// most 6 t to the state, and the state is held at that summed through its pole,
            /// `6 t / (1 - |rho|)`, taken twice as the second-order bound takes its own; the low node
            /// then adds at most 3 t and the node formed from it 2 t.
            template <typename R>
            R pole_held(R g, const section_numbers<R>& n, const node_mix<R>& mix, R& least) noexcept {
                const R level = static_cast<R>(6) / n.away;
                const R low   = R{2} * level / (R{1} + g) + static_cast<R>(3);
                least         = smaller(least, level);
                return magnitude(mix.m1) * low + R{2};
            }

            /// A second-order section's numbers: src/svf_design.cpp's `numbers_of`, its row's mixes the
            /// node's, and three more.
            ///
            /// `skew`. The transition is ((2 a1 - 1, -2 a2), (2 a2, 1 - 2 g a2)), its diagonal's difference
            /// 2 h; what its squares sum to less its poles' squares is (2 h)^2 where the poles are complex
            /// and (4 a2)^2 where they are real, and the two are one where they meet.
            ///
            /// `most` and `slope`, on the unit circle, where s = j x and x = tan(w / 2) / g. The
            /// denominator u = (1 - x^2)^2 + k^2 x^2 is at least (k^2 / 4) (1 + x^2)^2 for k to 2, and
            /// dx / dw = (1 + g^2 x^2) / (2 g). The low and the high node are at most 1, or
            /// 1 / (k sqrt(1 - k^2 / 4)) at a k below sqrt(2), and their derivatives in s are at most
            /// 2 sqrt(1 + x^2) / u, whose products with 1 and with x^2 are each at most 8 / k^2: so
            /// `slope` is (4 / k^2) (1 / g + g). The all-pass's is its delay, within
            /// 2 k (1 + x^2) / u, whose products are at most 8 / k: (4 / k) (1 / g + g).
            template <typename R>
            section_numbers<R> numbers_of_pair(R g, R k, const pair<R>& derived, const node_mix<R>& mix) noexcept {
                const R a1   = derived[0];
                const R a2   = derived[1];
                const R h    = catenae::detail::svf_half_damping(g, a1, a2);
                const R q    = g * a2;
                const R disc = h * h - static_cast<R>(4) * a1 * q;
                R       away = R{0};
                R       decay{};
                if (disc < R{0}) {
                    const R taken = smaller(R{2} * h, k_margin_cap<R>);
                    decay         = -std::log1p(-taken) / R{2};
                    away          = taken / (R{1} + std::sqrt(R{1} - taken));
                }
                else {
                    const R r      = std::sqrt(disc);
                    const R margin = R{2} * smaller(q * (R{1} + R{2} * a1 / (h + r)), a1 * (R{1} + R{2} * q / (h + r)));
                    away           = smaller(margin, k_margin_cap<R>);
                    decay          = -std::log1p(-away);
                }
                const R    skew    = disc < R{0} ? R{2} * h : static_cast<R>(4) * a2;
                const R    gap     = magnitude(R{2} - k);
                const R    kappa   = gap > static_cast<R>(1e-6) ? std::sqrt((R{2} + k) / gap) : k_kappa_cap<R>;
                const R    ga2     = g * a2;
                const R    c1      = mix.m1 * a1 + mix.m2 * g * a1;
                const R    c2      = -mix.m1 * a2 + mix.m2 * (R{1} - ga2);
                const bool allpass = !(magnitude(mix.m2) > R{0}); // of the three nodes a band takes, the one with no v2
                const R    peak    = k * k < R{2} ? R{1} / (k * std::sqrt(R{1} - k * k / static_cast<R>(4))) : R{1};
                const R    turn    = static_cast<R>(4) / k * (R{1} / g + g);
                return {decay,
                        std::exp(-decay),
                        away,
                        kappa,
                        skew,
                        R{2} * a2 * std::sqrt(R{1} + g * g),
                        std::sqrt(c1 * c1 + c2 * c2),
                        magnitude(mix.m0 + mix.m1 * a2 + mix.m2 * ga2),
                        allpass ? R{1} : peak,
                        allpass ? turn : turn / k,
                        R{0}};
            }

            /// A first-order section's numbers, in the same terms. Its state moves as
            /// `s' = (1 - 2G) s + 2G x`, so its pole is (1 - g) / (1 + g), 1 less its magnitude
            /// `2 min(g, 1) / (1 + g)` with no subtraction; its low node is `G x + (1 - G) s`, and
            /// `1 - G` is `1 / (1 + g)`. Its transition is a number, so its condition is 1 and it has
            /// no skew; its response is at most 1, and the derivative of its all-pass's is at most
            /// `1 / g + g`, a side's half that.
            template <typename R>
            section_numbers<R> numbers_of_pole(R g, R big_g, const node_mix<R>& mix) noexcept {
                const R away  = smaller(R{2} * smaller(g, R{1}) / (R{1} + g), k_margin_cap<R>);
                const R decay = -std::log1p(-away);
                const R rest  = R{1} / (R{1} + g);
                return {decay,
                        std::exp(-decay),
                        away,
                        R{1},
                        R{0},
                        R{2} * big_g,
                        magnitude(mix.m1) * rest,
                        magnitude(mix.m0 + mix.m1 * big_g),
                        R{1},
                        R{1} / g + g,
                        R{0}};
            }

            /// src/svf_design.cpp's `growth`: the logarithm of the most the cascade's states can be, in
            /// units of the slowest section's decay over n frames, from a start of norm 1. A power's bound
            /// is this file's, and the running sums are kept in a scale of their own, `unit` a start of
            /// norm 1 in it and `lifted` its logarithm: the same value, wherever it was finite.
            template <typename R>
            R growth(const section_numbers<R>* sections, std::size_t count, R n) noexcept {
                R drive  = R{0};
                R radius = R{0};
                R worst  = R{0};
                R unit   = R{1};
                R lifted = R{0};
                for (std::size_t i = 0; i < count; ++i) {
                    const section_numbers<R>& s    = sections[i];
                    const R                   kap  = smaller(s.kappa, R{1} + s.skew * n / s.rho);
                    const R                   top  = larger(s.rho, radius);
                    const R                   gap  = magnitude(s.rho - radius);
                    const R                   conv = (gap * n <= top ? n : top / gap) / top;
                    const R                   mine = kap * (unit + s.b * drive * conv);
                    drive                          = s.c * mine + s.d * drive;
                    radius                         = top;
                    worst                          = larger(worst, mine);
                    while (larger(worst, drive) * k_step_down<R> > R{1}) {
                        drive *= k_step_down<R>;
                        worst *= k_step_down<R>;
                        unit *= k_step_down<R>;
                        lifted += k_step_nepers<R>;
                    }
                }
                return std::log(worst) + lifted;
            }

            /// src/svf_design.cpp's `tail_for`, as it is.
            template <typename R>
            std::size_t tail_for(const section_numbers<R>* sections, std::size_t count, R nepers) noexcept {
                R slowest = sections[0].decay;
                for (std::size_t i = 0; i < count; ++i) {
                    slowest = smaller(slowest, sections[i].decay);
                }
                const R need = nepers + k_half_ln_two<R>;
                R       n    = need / slowest;
                for (int pass = 0; pass < k_tail_passes; ++pass) {
                    const R    after   = (need + growth(sections, count, n)) / slowest;
                    const bool settled = after - n < static_cast<R>(0.5);
                    n                  = after;
                    if (settled) {
                        break;
                    }
                }
                const R           scaled = n * static_cast<R>(1.0009765625);
                const std::size_t most   = std::numeric_limits<std::size_t>::max();
                if (!(scaled < static_cast<R>(most - 16))) {
                    return most;
                }
                auto whole = static_cast<std::size_t>(scaled);
                if (static_cast<R>(whole) < scaled) {
                    ++whole;
                }
                return whole + 2 * count;
            }

            /// The most a path makes of a bounded input, the sum of its impulse response's magnitudes, from
            /// the largest magnitude of its response and of that response's derivative in frequency.
            /// Carlson's inequality ("Une inegalite", Arkiv for Matematik, Astronomi och Fysik 25B, 1934):
            /// over n from 1, `(sum |h|)^4 <= pi^2 (sum h^2) (sum n^2 h^2)`. By Parseval the two sums are
            /// at most the squares of the two magnitudes, and h[0] is at most the first. An all-pass is 1 in the first
            /// and adds its delay to the second, so a path's figure grows as the square root of its
            /// delay, where the product of its sections' own figures grows with every section.
            template <typename R>
            R gain_of(R most, R slope) noexcept {
                return most + std::sqrt(k_pi<R> * most * slope);
            }

            /// One band's path, a section at a time, and what its output can be held at.
            template <typename R>
            struct path {
                std::array<section_numbers<R>, k_path_sections> sections{};
                std::size_t                                     count = 0;
                R                                               least = std::numeric_limits<R>::max();

                void pole(R g, const node_mix<R>& mix) noexcept {
                    sections[count]      = numbers_of_pole(g, one_pole_derived(g), mix);
                    sections[count].held = pole_held(g, sections[count], mix, least);
                    ++count;
                }

                void pair_of(R g, R k, const node_mix<R>& mix) noexcept {
                    const pair<R> derived = two_pole_derived(g, k);
                    sections[count]       = numbers_of_pair(g, k, derived, mix);
                    sections[count].held  = pair_held(g, derived, sections[count], mix, least);
                    ++count;
                }

                /// What the band's output can be held at: each section's own, through the sections after
                /// it, summed. The kernel is linear but for what a flush adds, so the sum is a bound.
                R held() const noexcept {
                    R most  = R{1};
                    R slope = R{0};
                    R sum   = R{0};
                    for (std::size_t i = count; i > 0; --i) {
                        const section_numbers<R>& s = sections[i - 1];
                        sum += s.held * gain_of(most, slope);
                        slope = slope * s.most + s.slope * most;
                        most *= s.most;
                    }
                    return sum;
                }
            };

            /// The sections a band passes at crossover `g` as a side of its split: crossover.h's plan.
            template <typename R>
            void side_of(path<R>& p, R g, std::size_t order, bool paired, bool high) noexcept {
                for (std::size_t j = 0; j < side_count(order, paired); ++j) {
                    const plan_section what = side_section(order, paired, j);
                    if (what.one_pole) {
                        p.pole(g, high ? node_mix<R>{R{1}, R{-1}, R{0}} : node_mix<R>{R{0}, R{1}, R{0}});
                    }
                    else {
                        const R k = plan_k<R>(order, what.pair);
                        p.pair_of(g, k, high ? node_mix<R>{R{1}, -k, R{-1}} : node_mix<R>{R{0}, R{0}, R{1}});
                    }
                }
            }

            /// The sections a band passes at crossover `g` as its all-pass.
            template <typename R>
            void allpass_of(path<R>& p, R g, std::size_t order) noexcept {
                for (std::size_t a = 0; a < allpass_count(order); ++a) {
                    const plan_section what = allpass_section(order, a);
                    if (what.one_pole) {
                        p.pole(g, node_mix<R>{R{-1}, R{2}, R{0}});
                    }
                    else {
                        const R k = plan_k<R>(order, what.pair);
                        p.pair_of(g, k, node_mix<R>{R{1}, R{-2} * k, R{0}});
                    }
                }
            }

            /// The group delay, in frames, of the all-pass of a crossover at `g`, at the frequency whose
            /// `tan(w / 2)` is `t`; `nyquist` for the limit as it grows. A first-order all-pass delays
            /// `g (1 + t^2) / (g^2 + t^2)`, and a second-order one, with W = t / g,
            /// `k (1 + W^2) (1 + g^2 W^2) / (g ((1 - W^2)^2 + k^2 W^2))`, formed in 1 / W above 1.
            template <typename R>
            R allpass_delay(R g, R t, bool nyquist, std::size_t order) noexcept {
                R delay = R{0};
                for (std::size_t a = 0; a < allpass_count(order); ++a) {
                    const plan_section what = allpass_section(order, a);
                    if (what.one_pole) {
                        delay += nyquist ? g : g * (R{1} + t * t) / (g * g + t * t);
                        continue;
                    }
                    const R k = plan_k<R>(order, what.pair);
                    if (nyquist) {
                        delay += k * g;
                        continue;
                    }
                    const R w = t / g;
                    if (w <= R{1}) {
                        const R w2  = w * w;
                        const R gap = R{1} - w2;
                        delay += k * (R{1} + w2) * (R{1} + g * g * w2) / (g * (gap * gap + k * k * w2));
                    }
                    else {
                        const R u   = g / t;
                        const R u2  = u * u;
                        const R gap = u2 - R{1};
                        delay += k * (u2 + R{1}) * (u2 + g * g) / (g * (gap * gap + k * k * u2));
                    }
                }
                return delay;
            }

            /// The group delay of the bands' sum, the product of every crossover's all-pass.
            template <typename R>
            R sum_delay(const R* g, std::size_t splits, R t, bool nyquist, std::size_t order) noexcept {
                R delay = R{0};
                for (std::size_t s = 0; s < splits; ++s) {
                    delay += allpass_delay(g[s], t, nyquist, order);
                }
                return delay;
            }

            template <typename R>
            catenae::svf_numbers numbers_for(const R* g, std::size_t splits, std::size_t order, bool paired) noexcept {
                catenae::svf_numbers numbers{};

                // The latency: the sum's delay at DC, and its largest departure over the card's points.
                const R nominal = sum_delay(g, splits, R{0}, false, order);
                R       worst   = magnitude(sum_delay(g, splits, R{0}, true, order) - nominal);
                for (std::size_t s = 0; s < splits; ++s) {
                    R scale = static_cast<R>(0.25);
                    for (int j = -8; j <= 8; ++j) {
                        worst = larger(worst, magnitude(sum_delay(g, splits, g[s] * scale, false, order) - nominal));
                        scale *= static_cast<R>(1.189207115002721);
                    }
                }
                numbers.nominal_latency   = static_cast<float>(nominal);
                numbers.latency_deviation = static_cast<float>(worst);

                // The tails and the residue: the longest band's, each band the cascade it passes.
                std::size_t exact     = 0;
                std::size_t practical = 0;
                R           held      = R{0};
                bool        finite    = true;
                for (std::size_t band = 0; band <= splits; ++band) {
                    path<R>     p;
                    std::size_t lo = 0;
                    std::size_t hi = splits;
                    while (lo < hi) {
                        const std::size_t mid  = tree_middle(lo, hi);
                        const bool        high = band > mid;
                        side_of(p, g[mid], order, paired, high);
                        if (high) {
                            for (std::size_t s = lo; s < mid; ++s) {
                                allpass_of(p, g[s], order);
                            }
                            lo = mid + 1;
                        }
                        else {
                            for (std::size_t s = mid + 1; s < hi; ++s) {
                                allpass_of(p, g[s], order);
                            }
                            hi = mid;
                        }
                    }
                    const std::size_t e = tail_for(p.sections.data(), p.count, k_range_nepers<R> - std::log(p.least));
                    const std::size_t q = tail_for(p.sections.data(), p.count, k_practical_nepers<R>);
                    exact               = e > exact ? e : exact;
                    practical           = q > practical ? q : practical;
                    const R h           = p.held();
                    finite              = finite && catenae::detail::svf_finite(h);
                    held                = larger(held, h);
                }
                numbers.tail_frames           = exact;
                numbers.practical_tail_frames = practical;
                const R level                 = held * std::numeric_limits<R>::min();
                numbers.flush_residue         = level < static_cast<R>(std::numeric_limits<float>::min())
                                                    ? std::numeric_limits<float>::denorm_min()
                                                    : static_cast<float>(level);
                if (!finite) {
                    // `larger` passes over a value that is not a number: `from_spec()` refuses this one.
                    numbers.flush_residue = std::numeric_limits<float>::infinity();
                }
                return numbers;
            }

        } // namespace

        catenae::svf_numbers crossover_numbers(const float* g, std::size_t splits, std::size_t order,
                                               bool paired) noexcept {
            return numbers_for(g, splits, order, paired);
        }

        catenae::svf_numbers crossover_numbers(const double* g, std::size_t splits, std::size_t order,
                                               bool paired) noexcept {
            return numbers_for(g, splits, order, paired);
        }

    } // namespace detail

} // namespace sketch
