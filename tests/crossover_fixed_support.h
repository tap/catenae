/// @file crossover_fixed_support.h
/// @brief The crossover in Q4.27 written again from its requirements, with 128-bit arithmetic of its
/// own: the reference its battery holds the stage to, bit for bit, and the search for the input that
/// is worst for a node over a list of designs.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_CROSSOVER_FIXED_SUPPORT_H
#define CATENAE_TESTS_CROSSOVER_FIXED_SUPPORT_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace crossover_fixed_support {

    // --- 128-bit arithmetic in two words, on every compiler --------------------------------------

    /// A signed 128-bit value in two's complement.
    struct wide {
        std::uint64_t hi;
        std::uint64_t lo;
    };

    inline wide from(std::int64_t v) {
        return {v < 0 ? ~std::uint64_t{0} : std::uint64_t{0}, static_cast<std::uint64_t>(v)};
    }

    inline wide add(wide a, wide b) {
        const std::uint64_t lo = a.lo + b.lo;
        return {a.hi + b.hi + (lo < a.lo ? 1U : 0U), lo};
    }

    inline wide negate(wide a) {
        return add({~a.hi, ~a.lo}, from(1));
    }

    inline wide less(wide a, wide b) {
        return add(a, negate(b));
    }

    inline bool negative(wide a) {
        return (a.hi >> 63U) != 0U;
    }

    /// a x 2^s, s from 1 to 63.
    inline wide up(wide a, unsigned s) {
        return {(a.hi << s) | (a.lo >> (64U - s)), a.lo << s};
    }

    /// floor(a / 2^s), s from 1 to 63.
    inline wide down(wide a, unsigned s) {
        const std::uint64_t fill = negative(a) ? ~std::uint64_t{0} << (64U - s) : std::uint64_t{0};
        return {(a.hi >> s) | fill, (a.lo >> s) | (a.hi << (64U - s))};
    }

    /// a b exactly, for a b below 2^32 in magnitude and a product within 128 bits.
    inline wide times(wide a, std::int64_t b) {
        const std::uint64_t n    = b < 0 ? ~static_cast<std::uint64_t>(b) + 1U : static_cast<std::uint64_t>(b);
        const std::uint64_t low  = (a.lo & 0xffffffffU) * n;
        const std::uint64_t high = (a.lo >> 32U) * n + (low >> 32U);
        const wide          p    = {a.hi * n + (high >> 32U), (high << 32U) | (low & 0xffffffffU)};
        return b < 0 ? negate(p) : p;
    }

    inline wide times(std::int64_t a, std::int64_t b) {
        return times(from(a), b);
    }

    /// a / 2^s rounded half up, s from 2 to 63.
    inline wide half_up(wide a, unsigned s) {
        return down(add(a, up(from(1), s - 1U)), s);
    }

    /// Whether a value is within plus and minus `limit`, and it, or the nearer of the two.
    struct held {
        std::int64_t value;
        bool         within;
    };

    inline held hold(wide a, std::int64_t limit) {
        if (negative(less(from(limit), a))) {
            return {limit, false};
        }
        if (negative(less(a, from(-limit)))) {
            return {-limit, false};
        }
        return {static_cast<std::int64_t>(a.lo), true};
    }

    /// A value as a double, for a report.
    inline double number(wide a) {
        const wide   m = negative(a) ? negate(a) : a;
        const double v = std::ldexp(static_cast<double>(m.hi), 64) + static_cast<double>(m.lo);
        return negative(a) ? -v : v;
    }

    constexpr std::int64_t k_most  = std::numeric_limits<std::int64_t>::max();
    constexpr std::int64_t k_state = std::int64_t{180} << 55U; ///< 180 full scales, of 2^55 each
    constexpr std::int64_t k_joint = std::int64_t{64} << 55U;  ///< 64 of them
    constexpr double       k_one   = 2251799813685248.0;       ///< 1.0 in a node, 2^51

    // --- A crossover's words (CAT-CROSSOVER-DESIGN-027) ------------------------------------------

    /// The `k` of a crossover's pairs in Q5.26, the sharpest last: the Butterworth's of half the order.
    inline std::vector<std::int64_t> ks_of(std::size_t order) {
        const std::size_t         pairs = order / 4;
        std::vector<std::int64_t> ks;
        for (std::size_t i = 0; i < pairs; ++i) {
            const double turn = static_cast<double>(2 * (pairs - i) - 1) / static_cast<double>(4 * pairs);
            ks.push_back(static_cast<std::int64_t>(
                std::floor(2.0 * std::sin(3.14159265358979323846 * turn) * 67108864.0 + 0.5)));
        }
        return ks;
    }

    /// A pair's two words beside its crossover's `g`.
    struct pair_words {
        std::int64_t a1;
        std::int64_t a2;
    };

    inline pair_words pair_of(std::int64_t g, std::int64_t k) {
        const std::int64_t d  = (std::int64_t{1} << 52U) + g * (g + k);
        const std::int64_t r  = (std::int64_t{1} << 50U) / (d >> 32U);
        const wide         to = less(up(up(from(1), 41U), 42U), times(d, r)); // 2^83 less d r
        const std::int64_t a1 = static_cast<std::int64_t>(down(down(times(to, r), 41U), 41U).lo);
        return {a1, static_cast<std::int64_t>(half_up(times(g, a1), 26U).lo)};
    }

    // --- The tree (CAT-CROSSOVER-004, 005 and 048, CAT-BAND-NODES-009) ---------------------------

    /// What a run passed: how often a `v2`, a state or a node was held and a band clipped, and the
    /// largest of the last three before it was, in units of 1.0.
    struct account {
        std::size_t words      = 0;
        std::size_t states     = 0;
        std::size_t joints     = 0;
        std::size_t bands      = 0;
        double      most_state = 0.0;
        double      most_joint = 0.0;
        double      most_band  = 0.0;
    };

    /// One section's memory: V is std::int64_t in the kernel, and double where nothing is held or
    /// rounded and 1.0 is 1.
    template <typename V>
    struct memory {
        V ic1 = V{0};
        V ic2 = V{0};
    };

    /// What a section's frame gives its nodes: `v1`, `v2` and the input.
    template <typename V>
    struct advanced {
        V v1;
        V v2;
        V x;
    };

    /// The node a side or an all-pass takes of it.
    enum class takes : std::uint8_t { low, high, allpass };

    /// The three words of a pair at its crossover, and its `k`.
    struct section_words {
        std::int64_t g;
        std::int64_t k;
        pair_words   a;
    };

    /// One frame of a section on `x`, its memory moved on.
    inline advanced<std::int64_t> advance(const section_words& w, memory<std::int64_t>& m, std::int64_t x,
                                          account& met) {
        const std::int64_t v3 = x - m.ic2;
        const auto v1 = static_cast<std::int64_t>(half_up(add(times(m.ic1, w.a.a1), times(v3, w.a.a2)), 30U).lo);
        const held v2 = hold(half_up(add(up(from(m.ic2), 26U), times(v1, w.g)), 26U), k_most);
        const wide s1 = less(up(from(v1), 1U), from(m.ic1));
        const wide s2 = less(up(from(v2.value), 1U), from(m.ic2));
        const held i1 = hold(s1, k_state);
        const held i2 = hold(s2, k_state);
        met.words += v2.within ? 0U : 1U;
        met.states += (i1.within ? 0U : 1U) + (i2.within ? 0U : 1U);
        met.most_state = std::max({met.most_state, std::fabs(number(s1)) / k_one, std::fabs(number(s2)) / k_one});
        m              = {i1.value, i2.value};
        return {v1, v2.value, x};
    }

    /// A node of that frame, held.
    inline std::int64_t node_of(const section_words& w, const advanced<std::int64_t>& a, takes t, account& met) {
        wide node = from(a.v2);
        if (t == takes::high) {
            node = half_up(less(less(up(from(a.x), 26U), times(a.v1, w.k)), up(from(a.v2), 26U)), 26U);
        }
        if (t == takes::allpass) {
            node = half_up(less(up(from(a.x), 26U), times(a.v1, 2 * w.k)), 26U);
        }
        const held out = hold(node, k_joint);
        met.joints += out.within ? 0U : 1U;
        met.most_joint = std::max(met.most_joint, std::fabs(number(node)) / k_one);
        return out.value;
    }

    /// The same of the same words with nothing rounded and nothing held.
    inline advanced<double> advance(const section_words& w, memory<double>& m, double x, account& met) {
        const double v1 =
            (static_cast<double>(w.a.a1) * m.ic1 + static_cast<double>(w.a.a2) * (x - m.ic2)) / 1073741824.0;
        const double v2 = m.ic2 + static_cast<double>(w.g) / 67108864.0 * v1;
        m               = {2.0 * v1 - m.ic1, 2.0 * v2 - m.ic2};
        met.most_state  = std::max({met.most_state, std::fabs(m.ic1), std::fabs(m.ic2)});
        return {v1, v2, x};
    }

    inline double node_of(const section_words& w, const advanced<double>& a, takes t, account& met) {
        const double k    = static_cast<double>(w.k) / 67108864.0;
        const double node = t == takes::low ? a.v2 : (t == takes::high ? a.x - k * a.v1 - a.v2 : a.x - 2.0 * k * a.v1);
        met.most_joint    = std::max(met.most_joint, std::fabs(node));
        return node;
    }

    /// A sample as the tree's input, and a band as its sample.
    inline std::int64_t input_of(std::int32_t x) {
        return std::int64_t{x} * (std::int64_t{1} << 24U);
    }

    inline double input_of(double x) {
        return x;
    }

    inline void write(std::int64_t x, std::int32_t& out, account& met) {
        const auto v     = static_cast<std::int64_t>(half_up(from(x), 24U).lo);
        const auto least = std::int64_t{std::numeric_limits<std::int32_t>::min()};
        const auto most  = std::int64_t{std::numeric_limits<std::int32_t>::max()};
        met.bands += v < least || v > most ? 1U : 0U;
        met.most_band = std::max(met.most_band, std::fabs(number(from(x))) / k_one);
        out           = static_cast<std::int32_t>(std::min(std::max(v, least), most));
    }

    inline void write(double x, double& out, account& met) {
        met.most_band = std::max(met.most_band, std::fabs(x));
        out           = x;
    }

    /// How many sections the tree over the crossovers `[lo, hi)` has.
    inline std::size_t sections(std::size_t order, std::size_t lo, std::size_t hi) {
        if (lo == hi) {
            return 0;
        }
        const std::size_t mid = lo + (hi - lo - 1) / 2;
        return order - 1 + (hi - lo - 1) * (order / 4) + sections(order, lo, mid) + sections(order, mid + 1, hi);
    }

    /// Every pair's words at these `g`, a crossover's pairs in order.
    inline std::vector<section_words> words_of(std::size_t order, const std::vector<std::int64_t>& g) {
        const std::vector<std::int64_t> ks = ks_of(order);
        std::vector<section_words>      out;
        out.reserve(g.size() * ks.size());
        for (const std::int64_t one : g) {
            for (const std::int64_t k : ks) {
                out.push_back({one, k, pair_of(one, k)});
            }
        }
        return out;
    }

    /// One channel of a crossover, and one frame of it: V is the kernel's std::int64_t over samples of
    /// 32 bits, or double over double.
    template <typename V, typename Sample>
    struct channel {
        std::size_t            pairs;    ///< a crossover's
        std::size_t            splits;   ///< how many crossovers
        std::size_t            order;    ///< its order
        std::vector<memory<V>> memories; ///< a section's each, in the tree's order
        std::vector<V>         joints;   ///< every node of the last frame, in the order they were taken
        account                met{};

        channel(std::size_t order_in, std::size_t bands)
        : pairs(order_in / 4)
        , splits(bands - 1)
        , order(order_in)
        , memories(sections(order_in, 0, bands - 1)) {}

        /// One frame at these words: a sample to its bands, the lowest first.
        void frame(const std::vector<section_words>& words, Sample x, Sample* out) {
            joints.clear();
            tree(words, 0, splits, 0, input_of(x), out);
        }

      private:
        V take(const section_words& w, const advanced<V>& a, takes t) {
            joints.push_back(node_of(w, a, t, met));
            return joints.back();
        }

        V run(const section_words& w, std::size_t at, V x, takes t) {
            return take(w, advance(w, memories[at], x, met), t);
        }

        void tree(const std::vector<section_words>& words, std::size_t lo, std::size_t hi, std::size_t at, V x,
                  Sample* out) {
            if (lo == hi) {
                write(x, out[lo], met);
                return;
            }
            const std::size_t    mid    = lo + (hi - lo - 1) / 2;
            const section_words* own    = words.data() + mid * pairs;
            const advanced<V>    shared = advance(own[0], memories[at++], x, met);
            V                    low    = take(own[0], shared, takes::low);
            V                    high   = take(own[0], shared, takes::high);
            for (std::size_t j = 1; j < 2 * pairs; ++j) {
                low = run(own[j % pairs], at++, low, takes::low);
            }
            for (std::size_t j = 1; j < 2 * pairs; ++j) {
                high = run(own[j % pairs], at++, high, takes::high);
            }
            for (std::size_t p = (mid + 1) * pairs; p < hi * pairs; ++p) {
                low = run(words[p], at++, low, takes::allpass);
            }
            for (std::size_t p = lo * pairs; p < mid * pairs; ++p) {
                high = run(words[p], at++, high, takes::allpass);
            }
            tree(words, lo, mid, at, low, out);
            tree(words, mid + 1, hi, at + sections(order, lo, mid), high, out);
        }
    };

    using kernel = channel<std::int64_t, std::int32_t>; ///< the model of the stage
    using linear = channel<double, double>;             ///< the same words, unrounded and unheld

    // --- A ramp (CAT-CROSSOVER-015, 018 to 021 and 049) ------------------------------------------

    /// The `g` of each frame: a design set runs as the next frame does.
    struct ramp {
        std::vector<std::int64_t> goal;
        std::vector<std::int64_t> now; ///< what the last frame ran
        std::vector<std::int64_t> step;
        std::uint32_t             left = 0;

        explicit ramp(const std::vector<std::int64_t>& at)
        : goal(at)
        , now(at)
        , step(at.size(), 0) {}

        /// The `g` of the next frame, the stage's design being `to` over `frames`.
        const std::vector<std::int64_t>& next(const std::vector<std::int64_t>& to, std::uint32_t frames) {
            if (to != goal) {
                goal = to;
                left = std::min(frames, std::uint32_t{1} << 24U);
                for (std::size_t s = 0; s < to.size() && left > 0U; ++s) {
                    // Toward zero, as an integer division is; 2^30 times a difference of 31 bits fits.
                    step[s] = (goal[s] - now[s]) * (std::int64_t{1} << 30U) / std::int64_t{left};
                }
            }
            left = left > 0U ? left - 1U : 0U;
            for (std::size_t s = 0; s < goal.size(); ++s) {
                now[s] = left == 0U
                             ? goal[s]
                             : goal[s] - static_cast<std::int64_t>(down(times(step[s], std::int64_t{left}), 30U).lo);
            }
            return now;
        }
    };

    // --- The input that is worst for one value ----------------------------------------------------

    /// The designs a crossover ran, each for its frames, and then the last for as long as is asked.
    struct moves {
        std::size_t                            order;
        std::vector<std::vector<std::int64_t>> g;
        std::vector<std::size_t>               frames; ///< how long each ran; the last one's is not read

        /// The `g` of frame `f` after the first design's rest.
        const std::vector<std::int64_t>& at(std::size_t f) const {
            std::size_t i = 0;
            for (; i + 1 < g.size() && f >= frames[i]; ++i) {
                f -= frames[i];
            }
            return g[i];
        }
    };

    /// What of a frame is watched.
    enum class part : std::uint8_t {
        node,  ///< a node, `index` in the order they are taken
        state, ///< a value of the memory the frame leaves, `ic1` and `ic2` of each section in turn
        band,  ///< a band
        sum    ///< every band's sum
    };

    /// A value of a frame.
    struct watched {
        part        what;
        std::size_t index;

        double of(const linear& c, const std::vector<double>& bands) const {
            switch (what) {
            case part::node:
                return c.joints[index];
            case part::state:
                return index % 2 == 0 ? c.memories[index / 2].ic1 : c.memories[index / 2].ic2;
            case part::band:
                return bands[index];
            case part::sum:
                break;
            }
            double sum = 0.0;
            for (const double b : bands) {
                sum += b;
            }
            return sum;
        }
    };

    /// What each frame's input of 1 adds to the watched value of frame `last`, with no rounding and no
    /// limit: the weights of frames 0 to `last` of the designs, worked back a frame at a time, a frame
    /// being linear in the memory and the input. So the input of 1 and -1 with their signs is the worst
    /// there is for that value, and the sum of their magnitudes what it comes to.
    inline std::vector<double> weights_of(const moves& designs, watched what, std::size_t last) {
        const std::size_t   bands = designs.g.front().size() + 1;
        const std::size_t   n     = 2 * sections(designs.order, 0, bands - 1);
        std::vector<double> row(n); // what the memory ahead of a frame adds to the watched value
        std::vector<double> next(n);
        std::vector<double> weights(last + 1);
        std::vector<double> out(bands);
        linear              c(designs.order, bands);
        for (std::size_t f = last + 1; f-- > 0;) {
            const std::vector<section_words> words = words_of(designs.order, designs.at(f));
            const auto                       gives = [&](std::size_t i) {
                // From a memory of 1 in value i alone, or from none and an input of 1.
                for (std::size_t s = 0; s < n / 2; ++s) {
                    c.memories[s] = {i == 2 * s ? 1.0 : 0.0, i == 2 * s + 1 ? 1.0 : 0.0};
                }
                c.frame(words, i == n ? 1.0 : 0.0, out.data());
                if (f == last) {
                    return what.of(c, out);
                }
                double sum = 0.0;
                for (std::size_t s = 0; s < n / 2; ++s) {
                    sum += row[2 * s] * c.memories[s].ic1 + row[2 * s + 1] * c.memories[s].ic2;
                }
                return sum;
            };
            weights[f] = gives(n);
            for (std::size_t i = 0; i < n; ++i) {
                next[i] = gives(i);
            }
            row.swap(next);
        }
        return weights;
    }

    /// The same of a crossover at rest at one design, which is its impulse's response turned about: frame
    /// `last` of `last + 1` alike.
    inline std::vector<double> weights_at_rest(std::size_t order, const std::vector<std::int64_t>& g, watched what,
                                               std::size_t last) {
        const std::vector<section_words> words = words_of(order, g);
        std::vector<double>              weights(last + 1);
        std::vector<double>              out(g.size() + 1);
        linear                           c(order, g.size() + 1);
        for (std::size_t n = 0; n <= last; ++n) {
            c.frame(words, n == 0 ? 1.0 : 0.0, out.data());
            weights[last - n] = what.of(c, out);
        }
        return weights;
    }

    // --- A band by its path alone ------------------------------------------------------------------

    /// A section a band passes, and the node of it the next one reads.
    struct passed {
        section_words w;
        takes         node;
    };

    /// The sections band `band` passes in the tree at these `g`: at each split its side's, and then the
    /// all-pass of each crossover the other side goes on to split at. `g.size() + 1` is the bands' sum, the
    /// all-passes of every crossover in a row (CAT-CROSSOVER-006).
    inline std::vector<passed> path_of(std::size_t order, const std::vector<std::int64_t>& g, std::size_t band) {
        const std::vector<section_words> words = words_of(order, g);
        const std::size_t                pairs = order / 4;
        std::vector<passed>              out;
        const auto                       allpasses = [&](std::size_t lo, std::size_t hi) {
            for (std::size_t p = lo * pairs; p < hi * pairs; ++p) {
                out.push_back({words[p], takes::allpass});
            }
        };
        std::size_t lo = 0;
        std::size_t hi = g.size();
        if (band > g.size()) {
            allpasses(lo, hi);
            return out;
        }
        while (lo != hi) {
            const std::size_t mid = lo + (hi - lo - 1) / 2;
            const bool        low = band <= mid;
            for (std::size_t j = 0; j < 2 * pairs; ++j) {
                out.push_back({words[mid * pairs + j % pairs], low ? takes::low : takes::high});
            }
            allpasses(low ? mid + 1 : lo, low ? hi : mid);
            lo = low ? lo : mid + 1;
            hi = low ? mid : hi;
        }
        return out;
    }

    /// `weights_at_rest` of a band or of the sum by the sections it passes, some tens where a tree has
    /// some hundreds, for as many frames as leave no value of its memory above 1e-9 of the input.
    inline std::vector<double> weights_along(const std::vector<passed>& path) {
        std::vector<memory<double>> memories(path.size());
        std::vector<double>         weights;
        account                     unread{};
        for (double left = 1.0; left > 1e-9;) {
            for (int n = 0; n < 256; ++n) {
                double x = weights.empty() ? 1.0 : 0.0;
                for (std::size_t i = 0; i < path.size(); ++i) {
                    x = node_of(path[i].w, advance(path[i].w, memories[i], x, unread), path[i].node, unread);
                }
                weights.push_back(x);
            }
            left = 0.0;
            for (const memory<double>& m : memories) {
                left = std::max({left, std::fabs(m.ic1), std::fabs(m.ic2)});
            }
        }
        std::reverse(weights.begin(), weights.end());
        return weights;
    }

    /// What the magnitudes of an input's weights come to: the most any input within 1.0 makes.
    inline double worst_of(const std::vector<double>& weights) {
        double sum = 0.0;
        for (const double w : weights) {
            sum += std::fabs(w);
        }
        return sum;
    }

} // namespace crossover_fixed_support

#endif // CATENAE_TESTS_CROSSOVER_FIXED_SUPPORT_H
