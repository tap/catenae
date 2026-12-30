/// @file crossover_design.cpp
/// @brief The crossover's designer, in float and in double, and in float for Q4.27: the words of the
/// crossovers at a spec's frequencies, and the latency, the tails and the residue of the bands they
/// make.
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

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/compiler.h"
#include "catenae/detail/crossover_kernel.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/expected.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "svf_design_parts.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        /// What `growth` takes its scale down by, 2^-40, and the logarithm of 2^40.
        template <typename R>
        constexpr R k_step_down = static_cast<R>(9.094947017729282e-13);
        template <typename R>
        constexpr R k_step_nepers = static_cast<R>(27.725887222397812);

        /// Whether the words W are the fixed kernel's.
        template <typename W>
        constexpr bool k_words_are_fixed = std::is_same<W, std::int32_t>::value;

        /// A word of `g` or of `k` as a number, a word of `a1` or `a2` as one, and a section's `1 - a1 -
        /// g a2`, exact but for its own rounding.
        template <typename W>
        auto row_number(W word) noexcept {
            if constexpr (k_words_are_fixed<W>) {
                return static_cast<float>(word) * k_row_lsb;
            }
            else {
                return word;
            }
        }

        template <typename W>
        auto pair_number(W word) noexcept {
            if constexpr (k_words_are_fixed<W>) {
                return static_cast<float>(word) * k_pair_lsb;
            }
            else {
                return word;
            }
        }

        template <typename W>
        auto half_of(W g, W a1, W a2) noexcept {
            if constexpr (k_words_are_fixed<W>) {
                return half_damping_of(g, a1, a2);
            }
            else {
                return svf_half_damping(g, a1, a2);
            }
        }

        /// A `g` below 32 as a word: itself where the words float, and the nearest Q5.26 where not, a tie
        /// to the even one.
        template <typename W, typename R>
        W word_of(R g) noexcept {
            if constexpr (k_words_are_fixed<W>) {
                return nearest<W>(g * 67108864.0f);
            }
            else {
                return g;
            }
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
        /// derivatives in s at most 2 sqrt(1 + x^2) / u, the low's, and x times that, the high's,
        /// whose products with 1 and with x^2 are each at most 8 / k^2: so `slope` is (4 / k^2) (1 / g + g). The
        /// all-pass's is its delay, within 2 k (1 + x^2) / u, whose products are at most 8 / k: (4 / k) (1 / g + g).
        template <typename R, typename W>
        CATENAE_NOINLINE crossover_section<R> numbers_of(W wg, W wk, W w1, W w2, const node_mix<R>& mix) noexcept {
            const R g    = row_number(wg);
            const R k    = row_number(wk);
            const R a1   = pair_number(w1);
            const R a2   = pair_number(w2);
            const R h    = half_of(wg, w1, w2);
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

        /// What a fixed section's node can be held at with no input, in a state's last bits: a frame rounds
        /// `v1` and `g v1` by half of one each, so it moves the states by at most 1 and `g + 1`, summed as
        /// above, and the node is rounded once more.
        CATENAE_NOINLINE float fixed_held_of(float g, const crossover_section<float>& n,
                                             const node_mix<float>& mix) noexcept {
            const float total = smaller(n.kappa / n.away, (1.0f + n.skew / n.away) / n.away);
            const float ic2   = g + 1.0f;
            const float node  = magnitude(mix.m1) + magnitude(mix.m2) * ic2 + 1.0f;
            return n.c * (total * std::sqrt(1.0f + ic2 * ic2)) + 0.5f * node;
        }

        /// What a fixed path's states can still give its output after the exact tail, in a state's last
        /// bits: a 1,024th of the sample's last bit each, through each section's `c` and `d`.
        float left_at_the_end(span<const crossover_section<float>> path) noexcept {
            constexpr float root_two = 1.4142135623730951f;
            constexpr float level    = static_cast<float>(std::uint32_t{1} << (k_svf_below<q4_27> - 10));
            float           left     = 0.0f;
            for (const crossover_section<float>& s : path) {
                left = s.c * root_two * level + s.d * left;
            }
            return left;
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
        template <typename R, typename W>
        R allpass_delay(R g, R t, span<const W> ks) noexcept {
            R delay = R{0};
            for (const W word : ks) {
                const R k = row_number(word);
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

        /// The crossovers a design holds: `g` and the pairs' words, and the Butterworth's `k`, in W, and
        /// what is asked of them in R.
        template <typename R, typename W>
        struct tree {
            span<const W> words;
            span<const W> ks;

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
        };

        /// One band's path as it is met, section by section, into the caller's storage.
        template <typename R, typename W>
        struct path_of {
            span<crossover_section<R>> storage;
            std::size_t                count = 0;
            R                          least = std::numeric_limits<R>::max();

            /// Section of pair `i` of crossover `s`, whose node is `mix`.
            void pass(const tree<R, W>& all, std::size_t s, std::size_t i, const node_mix<R>& mix) noexcept {
                const std::size_t     at   = s * all.each();
                const W               g    = all.words[at];
                const W               a1   = all.words[at + 1 + 2 * i];
                const W               a2   = all.words[at + 2 + 2 * i];
                crossover_section<R>& here = storage[count];
                here                       = numbers_of(g, all.ks[i], a1, a2, mix);
                if constexpr (k_words_are_fixed<W>) {
                    here.held = fixed_held_of(row_number(g), here, mix);
                }
                else {
                    here.held = held_of(g, a1, a2, here, mix, least);
                }
                ++count;
            }

            /// Crossover `s` as a side of its split.
            void side(const tree<R, W>& all, std::size_t s, bool high) noexcept {
                for (std::size_t j = 0; j < 2 * all.ks.size(); ++j) {
                    const std::size_t i = j % all.ks.size();
                    const R           k = row_number(all.ks[i]);
                    pass(all, s, i, high ? node_mix<R>{R{1}, -k, R{-1}} : node_mix<R>{R{0}, R{0}, R{1}});
                }
            }

            /// Crossover `s` as its all-pass.
            void allpass(const tree<R, W>& all, std::size_t s) noexcept {
                for (std::size_t i = 0; i < all.ks.size(); ++i) {
                    pass(all, s, i, node_mix<R>{R{1}, R{-2} * row_number(all.ks[i]), R{0}});
                }
            }

            /// What band `band` passes, in crossover_kernel.h's order.
            void walk(const tree<R, W>& all, std::size_t band) noexcept {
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
        /// times 2^(j / 4), j from -8 to 8. Out of line, as `tails_of` is: inlined into `designed` the two
        /// frames are one, past the library's limit on a function's stack on some targets.
        template <typename R, typename W>
        CATENAE_NOINLINE void latency_of(const tree<R, W>& all, svf_numbers& numbers) noexcept {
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

        /// The exact tail's span of a path in nepers: from the type's largest number to the least its
        /// sections are held at; in fixed point from a state's limit to a 1,024th of the sample's last bit,
        /// 180 times 2 to the bits of the sample and of its headroom and one more.
        template <typename R, typename W>
        R exact_nepers(const path_of<R, W>& walked) noexcept {
            if constexpr (k_words_are_fixed<W>) {
                constexpr auto doublings =
                    static_cast<float>(k_svf_format<q4_27>.headroom + k_svf_format<q4_27>.storage + 1);
                return k_ln_180 + doublings * (2.0f * k_half_ln_two<float>);
            }
            else {
                return k_range_nepers<R> - std::log(walked.least);
            }
        }

        /// What a path's band can be held at and what its states can still give it, in the units of its
        /// words' residue.
        template <typename R, typename W>
        R left_of(span<const crossover_section<R>> path) noexcept {
            if constexpr (k_words_are_fixed<W>) {
                return held_at_the_end(path) + left_at_the_end(path);
            }
            else {
                return held_at_the_end(path);
            }
        }

        /// The residue a stage reports, of the most any band is left at: for a flushed value, that many
        /// times the smallest normal one; for a rounded one the integer the band's sample can then be.
        template <typename R, typename W>
        float reported_residue(R held) noexcept {
            if constexpr (k_words_are_fixed<W>) {
                constexpr float below = 1.0f / static_cast<float>(std::uint32_t{1} << k_svf_below<q4_27>);
                constexpr float unit =
                    1.0f / static_cast<float>(std::uint32_t{1} << format_traits<q4_27>::fraction_bits);
                return std::floor(held * below + 0.5f) * unit;
            }
            else {
                const R level = held * std::numeric_limits<R>::min();
                return level < static_cast<R>(std::numeric_limits<float>::min())
                           ? std::numeric_limits<float>::denorm_min()
                           : static_cast<float>(level);
            }
        }

        /// The tails and the residue: the longest band's of each. Whether every number is finite.
        template <typename R, typename W>
        CATENAE_NOINLINE bool tails_of(const tree<R, W>& all, span<crossover_section<R>> storage,
                                       svf_numbers& numbers) noexcept {
            R    held   = R{0};
            bool finite = true;
            for (std::size_t band = 0; band <= all.splits(); ++band) {
                path_of<R, W> walked{storage};
                walked.walk(all, band);
                const span<const crossover_section<R>> path(storage.data(), walked.count);
                const std::size_t                      exact     = tail_for(path, exact_nepers(walked));
                const std::size_t                      practical = tail_for(path, k_practical_nepers<R>);
                numbers.tail_frames = exact > numbers.tail_frames ? exact : numbers.tail_frames;
                numbers.practical_tail_frames =
                    practical > numbers.practical_tail_frames ? practical : numbers.practical_tail_frames;
                const R mine = left_of<R, W>(path);
                finite       = finite && svf_finite(mine);
                held         = larger(held, mine);
            }
            numbers.flush_residue = reported_residue<R, W>(held);
            return finite && svf_finite(numbers.flush_residue) && svf_finite(numbers.nominal_latency)
                   && svf_finite(numbers.latency_deviation);
        }

        template <typename R, typename W>
        expected<svf_numbers, status> designed(span<const R> frequency, span<const W> ks, span<W> words,
                                               span<crossover_section<R>> path) noexcept {
            for (std::size_t s = 0; s < frequency.size(); ++s) {
                if (!svf_finite(frequency[s]) || (s > 0 && !(frequency[s - 1] < frequency[s]))) {
                    return unexpected(status::invalid_argument);
                }
            }
            const std::size_t each  = 1 + 2 * ks.size();
            const W           low   = word_of<W>(k_svf_g_low<R>);
            W                 below = W{0};
            for (std::size_t s = 0; s < frequency.size(); ++s) {
                const R f = frequency[s];
                if (f < svf_min_frequency<R> || f > crossover_max_frequency<R>) {
                    return unexpected(status::out_of_range);
                }
                const W g = word_of<W>(g_of(f));
                if (!crossover_accepted(g, below, low, ks.data(), ks.size(), words.data() + s * each)) {
                    return unexpected(status::out_of_range);
                }
                below = g;
            }
            const tree<R, W> all{span<const W>(words.data(), words.size()), ks};
            svf_numbers      numbers{};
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

    expected<svf_numbers, status> crossover_designed(span<const float> frequency, span<const std::int32_t> ks,
                                                     span<std::int32_t>             words,
                                                     span<crossover_section<float>> path) noexcept {
        return designed(frequency, ks, words, path);
    }

} // namespace detail


CATENAE_END_NAMESPACE
