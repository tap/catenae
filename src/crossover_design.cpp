/// @file crossover_design.cpp
/// @brief The crossover's designer, in float and in double: the words of the crossovers at a spec's
/// frequencies, and the latency, the tails and the residue of the bands they make.
//
// Copyright 2026 Timothy Place
//
// The latency is from the all-passes' closed forms. The tails and the residue are bounds over each
// band's path, the cascade of sections that band passes, after src/svf_design.cpp's, which are for
// four sections at most: a band here passes up to 38, and a product with a factor a section would
// pass float's largest value. Three things differ:
//
//   - The powers of a section's transition A. With A in Schur's form, rho its poles' larger magnitude
//     and t the element above its diagonal, |A^n| <= rho^n + n t rho^(n - 1). Here t is exact and
//     small, 2 h where the poles are complex and 4 a2 where they are real, both of the order of g.
//   - `growth` keeps what the sections before a section feed it in a scale of its own, taken down by
//     2^40 whenever it passes that.
//   - What a section's flushed values can be at the band's output goes through the rest of the path
//     at once, by `gain_of`, and not a section at a time.
//
// Everything is in the type R the stage's words are in, each constant written in R, so the float
// designer calls the maths library in single precision alone and links no software double.

#include "catenae/crossover_design.h"

#include <cmath>
#include <cstddef>
#include <limits>

#include "catenae/compiler.h"
#include "catenae/detail/crossover_kernel.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/expected.h"
#include "catenae/span.h"
#include "svf_design_parts.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        template <typename R>
        constexpr R k_half_ln_two = static_cast<R>(0.34657359027997264);

        /// 120 dB, in nepers: the practical tail's span.
        template <typename R>
        constexpr R k_practical_nepers = static_cast<R>(13.815510557964274);

        /// The logarithm of R's largest finite value over its smallest normal one.
        template <typename R>
        constexpr R k_range_nepers =
            static_cast<R>(std::numeric_limits<R>::digits == 24 ? 176.05938380262145 : 1418.1791314256482);

        /// The most a frame may be taken to remove of a pole's margin, 1 - 2^-20.
        template <typename R>
        constexpr R k_margin_cap = static_cast<R>(0.9999990463256836);

        /// The condition past which a section's eigenvectors are taken as coincident.
        template <typename R>
        constexpr R k_kappa_cap = static_cast<R>(1e6);

        /// What `growth` takes its scale down by, 2^-40, and the logarithm of 2^40.
        template <typename R>
        constexpr R k_step_down = static_cast<R>(9.094947017729282e-13);
        template <typename R>
        constexpr R k_step_nepers = static_cast<R>(27.725887222397812);

        /// The passes the tail's recurrence may take.
        constexpr int k_tail_passes = 64;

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

        /// What a node of a section is of its frame: of the input, of v1 and of v2.
        template <typename R>
        struct node_mix {
            R m0;
            R m1;
            R m2;
        };

        /// A section's numbers but for `held`. The transition is ((2 a1 - 1, -2 a2), (2 a2, 1 - 2 g
        /// a2)); its decay and condition are src/svf_design.cpp's. `most` and `slope` are on the unit
        /// circle, s = j x and x = tan(w / 2) / g. The denominator u = (1 - x^2)^2 + k^2 x^2 is at
        /// least (k^2 / 4) (1 + x^2)^2 for k to 2, and dx / dw = (1 + g^2 x^2) / (2 g). The low and
        /// the high node are at most 1, or 1 / (k sqrt(1 - k^2 / 4)) at a k below sqrt(2), and their
        /// derivatives in s at most 2 sqrt(1 + x^2) / u, whose products with 1 and with x^2 are each
        /// at most 8 / k^2: so `slope` is (4 / k^2) (1 / g + g). The all-pass's is its delay, within
        /// 2 k (1 + x^2) / u, whose products are at most 8 / k: (4 / k) (1 / g + g).
        template <typename R>
        CATENAE_NOINLINE crossover_section<R> numbers_of(R g, R k, R a1, R a2, const node_mix<R>& mix) noexcept {
            const R h    = svf_half_damping(g, a1, a2);
            const R ga2  = g * a2;
            const R disc = h * h - static_cast<R>(4) * a1 * ga2;
            R       away{};
            R       decay{};
            R       skew{};
            if (disc < R{0}) {
                const R taken = smaller(R{2} * h, k_margin_cap<R>);
                decay         = -std::log1p(-taken) / R{2};
                away          = taken / (R{1} + std::sqrt(R{1} - taken));
                skew          = R{2} * h;
            }
            else {
                const R r      = std::sqrt(disc);
                const R margin = R{2} * smaller(ga2 * (R{1} + R{2} * a1 / (h + r)), a1 * (R{1} + R{2} * ga2 / (h + r)));
                away           = smaller(margin, k_margin_cap<R>);
                decay          = -std::log1p(-away);
                skew           = static_cast<R>(4) * a2;
            }
            const R    gap     = magnitude(R{2} - k);
            const R    c1      = mix.m1 * a1 + mix.m2 * g * a1;
            const R    c2      = -mix.m1 * a2 + mix.m2 * (R{1} - ga2);
            const bool allpass = !(magnitude(mix.m2) > R{0}); // of the three nodes a band takes, the one with no v2
            const R    peak    = k * k < R{2} ? R{1} / (k * std::sqrt(R{1} - k * k / static_cast<R>(4))) : R{1};
            const R    turn    = static_cast<R>(4) / k * (R{1} / g + g);
            return {decay,
                    std::exp(-decay),
                    away,
                    gap > static_cast<R>(1e-6) ? std::sqrt((R{2} + k) / gap) : k_kappa_cap<R>,
                    skew,
                    R{2} * a2 * std::sqrt(R{1} + g * g),
                    std::sqrt(c1 * c1 + c2 * c2),
                    magnitude(mix.m0 + mix.m1 * a2 + mix.m2 * ga2),
                    allpass ? R{1} : peak,
                    allpass ? turn : turn / k,
                    R{0}};
        }

        /// What a section's node can be held at under flush-to-zero, in units of the smallest normal
        /// value, with no input: src/svf_design.cpp's `section_held`, the transition's powers summed by
        /// this file's bound. `least` takes the least of the sections' levels.
        template <typename R>
        CATENAE_NOINLINE R held_of(R g, R a1, R a2, const crossover_section<R>& n, const node_mix<R>& mix,
                                   R& least) noexcept {
            const R total = smaller(n.kappa / n.away, (R{1} + n.skew / n.away) / n.away);
            const R ic2   = static_cast<R>(6) * g + static_cast<R>(5);
            const R level = total * std::sqrt(static_cast<R>(49) + ic2 * ic2);
            const R state = R{2} * level;
            const R v1    = (a1 + a2) * state + static_cast<R>(3);
            const R v2    = state + g * v1 + R{2};
            least         = smaller(least, level);
            return magnitude(mix.m1) * v1 + magnitude(mix.m2) * v2 + static_cast<R>(5);
        }

        /// The logarithm of the most the path's states can be, in units of the slowest section's decay
        /// over n frames, from a start of norm 1: each section's own, and what the sections before it
        /// feed it. `unit` is a start of norm 1 in the scale the sums are in, `lifted` its logarithm.
        template <typename R>
        R growth(span<const crossover_section<R>> path, R n) noexcept {
            R drive  = R{0};
            R radius = R{0};
            R worst  = R{0};
            R unit   = R{1};
            R lifted = R{0};
            for (const crossover_section<R>& s : path) {
                const R kap  = smaller(s.kappa, R{1} + s.skew * n / s.rho);
                const R top  = larger(s.rho, radius);
                const R gap  = magnitude(s.rho - radius);
                const R conv = (gap * n <= top ? n : top / gap) / top;
                const R mine = kap * (unit + s.b * drive * conv);
                drive        = s.c * mine + s.d * drive;
                radius       = top;
                worst        = larger(worst, mine);
                while (larger(worst, drive) * k_step_down<R> > R{1}) {
                    drive *= k_step_down<R>;
                    worst *= k_step_down<R>;
                    unit *= k_step_down<R>;
                    lifted += k_step_nepers<R>;
                }
            }
            return std::log(worst) + lifted;
        }

        /// The frames in which every state of the path falls by exp(-nepers), a bound: src/svf_design.cpp's
        /// recurrence from the slowest decay alone, a part in 1,024 more and two frames a section.
        template <typename R>
        std::size_t tail_for(span<const crossover_section<R>> path, R nepers) noexcept {
            R slowest = path[0].decay;
            for (const crossover_section<R>& s : path) {
                slowest = smaller(slowest, s.decay);
            }
            const R need = nepers + k_half_ln_two<R>;
            R       n    = need / slowest;
            for (int pass = 0; pass < k_tail_passes; ++pass) {
                const R    after   = (need + growth(path, n)) / slowest;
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
            return whole + 2 * path.size();
        }

        /// The most a path makes of a bounded input, the sum of its impulse response's magnitudes, from
        /// the largest magnitude of its response, `most`, and of that response's derivative in
        /// frequency. Carlson's inequality over n from 1, `(sum |h|)^4 <= pi^2 (sum h^2) (sum n^2 h^2)`,
        /// and Parseval's theorem, by which the two sums are at most the squares of the two; h[0] is at
        /// most the first. An all-pass is 1 in the first and adds its delay to the second, so a path's
        /// figure grows as the square root of its delay.
        template <typename R>
        R gain_of(R most, R slope) noexcept {
            return most + std::sqrt(k_svf_pi<R> * most * slope);
        }

        /// What a path's output can be held at: each section's own, through the sections after it,
        /// summed. The kernel is linear but for what a flush adds, so the sum is a bound.
        template <typename R>
        R held_at_the_end(span<const crossover_section<R>> path) noexcept {
            R most  = R{1};
            R slope = R{0};
            R sum   = R{0};
            for (std::size_t i = path.size(); i > 0; --i) {
                const crossover_section<R>& s = path[i - 1];
                sum += s.held * gain_of(most, slope);
                slope = slope * s.most + s.slope * most;
                most *= s.most;
            }
            return sum;
        }

        /// The group delay, in frames, of the all-pass of a crossover at `g`, at the frequency whose
        /// `tan(w / 2)` is `t`: with W = t / g, a section's is `k (1 + W^2) (1 + g^2 W^2) / (g ((1 -
        /// W^2)^2 + k^2 W^2))`, formed in 1 / W above 1.
        template <typename R>
        R allpass_delay(R g, R t, span<const R> ks) noexcept {
            R delay = R{0};
            for (const R k : ks) {
                if (t <= g) {
                    const R w2  = (t / g) * (t / g);
                    const R gap = R{1} - w2;
                    delay += k * (R{1} + w2) * (R{1} + g * g * w2) / (g * (gap * gap + k * k * w2));
                }
                else {
                    const R u2  = (g / t) * (g / t);
                    const R gap = u2 - R{1};
                    delay += k * (u2 + R{1}) * (u2 + g * g) / (g * (gap * gap + k * k * u2));
                }
            }
            return delay;
        }

        /// The crossovers a design holds: `g` and the pairs' words, and the Butterworth's `k`.
        template <typename R>
        struct tree {
            span<const R> words;
            span<const R> ks;

            /// How many crossovers.
            std::size_t splits() const noexcept {
                return words.size() / each();
            }

            /// How many words each has.
            std::size_t each() const noexcept {
                return 1 + 2 * ks.size();
            }

            /// Crossover `s`'s `g`.
            R g(std::size_t s) const noexcept {
                return words[s * each()];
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
                    for (const R k : ks) {
                        sum += k * g(s);
                    }
                }
                return sum;
            }
        };

        /// One band's path as it is met, section by section, into the caller's storage.
        template <typename R>
        struct path_of {
            span<crossover_section<R>> storage;
            std::size_t                count = 0;
            R                          least = std::numeric_limits<R>::max();

            /// Section of pair `i` of crossover `s`, whose node is `mix`.
            void pass(const tree<R>& all, std::size_t s, std::size_t i, const node_mix<R>& mix) noexcept {
                const std::size_t     at   = s * all.each();
                const R               g    = all.words[at];
                const R               a1   = all.words[at + 1 + 2 * i];
                const R               a2   = all.words[at + 2 + 2 * i];
                crossover_section<R>& here = storage[count];
                here                       = numbers_of(g, all.ks[i], a1, a2, mix);
                here.held                  = held_of(g, a1, a2, here, mix, least);
                ++count;
            }

            /// Crossover `s` as a side of its split.
            void side(const tree<R>& all, std::size_t s, bool high) noexcept {
                for (std::size_t j = 0; j < 2 * all.ks.size(); ++j) {
                    const std::size_t i = j % all.ks.size();
                    pass(all, s, i, high ? node_mix<R>{R{1}, -all.ks[i], R{-1}} : node_mix<R>{R{0}, R{0}, R{1}});
                }
            }

            /// Crossover `s` as its all-pass.
            void allpass(const tree<R>& all, std::size_t s) noexcept {
                for (std::size_t i = 0; i < all.ks.size(); ++i) {
                    pass(all, s, i, node_mix<R>{R{1}, R{-2} * all.ks[i], R{0}});
                }
            }

            /// What band `band` passes, in crossover_kernel.h's order.
            void walk(const tree<R>& all, std::size_t band) noexcept {
                std::size_t lo = 0;
                std::size_t hi = all.splits();
                while (lo < hi) {
                    const std::size_t mid  = crossover_middle(lo, hi);
                    const bool        high = band > mid;
                    side(all, mid, high);
                    const std::size_t first = high ? lo : mid + 1;
                    const std::size_t last  = high ? mid : hi;
                    for (std::size_t s = first; s < last; ++s) {
                        allpass(all, s);
                    }
                    lo = high ? mid + 1 : lo;
                    hi = high ? hi : mid;
                }
            }
        };

        /// The latency: the sum's delay at DC, and its largest departure at Nyquist and at each corner
        /// times 2^(j / 4), j from -8 to 8.
        template <typename R>
        void latency_of(const tree<R>& all, svf_numbers& numbers) noexcept {
            const R nominal = all.delay(R{0});
            R       worst   = magnitude(all.delay_at_nyquist() - nominal);
            for (std::size_t s = 0; s < all.splits(); ++s) {
                R scale = static_cast<R>(0.25);
                for (int j = -8; j <= 8; ++j) {
                    worst = larger(worst, magnitude(all.delay(all.g(s) * scale) - nominal));
                    scale *= static_cast<R>(1.189207115002721);
                }
            }
            numbers.nominal_latency   = static_cast<float>(nominal);
            numbers.latency_deviation = static_cast<float>(worst);
        }

        /// The tails and the residue: the longest band's of each. Whether every number is finite.
        template <typename R>
        bool tails_of(const tree<R>& all, span<crossover_section<R>> storage, svf_numbers& numbers) noexcept {
            R    held   = R{0};
            bool finite = true;
            for (std::size_t band = 0; band <= all.splits(); ++band) {
                path_of<R> walked{storage};
                walked.walk(all, band);
                const span<const crossover_section<R>> path(storage.data(), walked.count);
                const std::size_t exact     = tail_for(path, k_range_nepers<R> - std::log(walked.least));
                const std::size_t practical = tail_for(path, k_practical_nepers<R>);
                numbers.tail_frames         = exact > numbers.tail_frames ? exact : numbers.tail_frames;
                numbers.practical_tail_frames =
                    practical > numbers.practical_tail_frames ? practical : numbers.practical_tail_frames;
                const R mine = held_at_the_end(path);
                finite       = finite && svf_finite(mine);
                held         = larger(held, mine);
            }
            const R level         = held * std::numeric_limits<R>::min();
            numbers.flush_residue = level < static_cast<R>(std::numeric_limits<float>::min())
                                        ? std::numeric_limits<float>::denorm_min()
                                        : static_cast<float>(level);
            return finite && svf_finite(numbers.flush_residue) && svf_finite(numbers.nominal_latency)
                   && svf_finite(numbers.latency_deviation);
        }

        template <typename R>
        expected<svf_numbers, status> designed(span<const R> frequency, span<const R> ks, span<R> words,
                                               span<crossover_section<R>> path) noexcept {
            for (std::size_t s = 0; s < frequency.size(); ++s) {
                if (!svf_finite(frequency[s]) || (s > 0 && !(frequency[s - 1] < frequency[s]))) {
                    return unexpected(status::invalid_argument);
                }
            }
            const std::size_t each  = 1 + 2 * ks.size();
            R                 below = R{0};
            for (std::size_t s = 0; s < frequency.size(); ++s) {
                const R f = frequency[s];
                if (f < svf_min_frequency<R> || f > crossover_max_frequency<R>) {
                    return unexpected(status::out_of_range);
                }
                const R g = g_of(f);
                if (!crossover_accepted(g, below, k_svf_g_low<R>, ks.data(), ks.size(), words.data() + s * each)) {
                    return unexpected(status::out_of_range);
                }
                below = g;
            }
            const tree<R> all{span<const R>(words.data(), words.size()), ks};
            svf_numbers   numbers{};
            latency_of(all, numbers);
            if (!tails_of(all, path, numbers)) {
                return unexpected(status::out_of_range);
            }
            return numbers;
        }

    } // namespace

    expected<svf_numbers, status> crossover_designed(span<const float> frequency, span<const float> ks,
                                                     span<float> words, span<crossover_section<float>> path) noexcept {
        return designed(frequency, ks, words, path);
    }

    expected<svf_numbers, status> crossover_designed(span<const double> frequency, span<const double> ks,
                                                     span<double>                    words,
                                                     span<crossover_section<double>> path) noexcept {
        return designed(frequency, ks, words, path);
    }

} // namespace detail


CATENAE_END_NAMESPACE
