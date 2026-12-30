// Copyright 2026 Timothy Place

/// @file walk.h
/// @brief The same tree as data, for any count of bands and order at run time, in the fixed kernel's
/// integers or in a floating type, with every node it forms handed to a watcher.
///
/// Throwaway (docs/sketches/crossover_fixed). `kernel.cpp` holds it to `kernel.h` in integers and to
/// catenae's own `crossover_kernel<double, ...>` in double, bit for bit.

#ifndef CATENAE_SKETCH_CROSSOVER_FIXED_WALK_H
#define CATENAE_SKETCH_CROSSOVER_FIXED_WALK_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

#include "kernel.h"

namespace sketch {

    enum class part { split, low, high, pass };

    struct op {
        part        kind;
        std::size_t split, pair, at, from, to, to_high;
    };

    struct walk {
        std::size_t              bands, order, pairs, values = 1, sections;
        std::vector<op>          ops;
        std::vector<std::size_t> outs;

        walk(std::size_t bands_, std::size_t order_)
        : bands(bands_)
        , order(order_)
        , pairs(order_ / 4)
        , sections(d::crossover_sections(order_, 0, bands_ - 1))
        , outs(bands_) {
            node(0, bands - 1, 0, 0);
        }

        std::size_t passes(std::size_t first, std::size_t last, std::size_t at, std::size_t x) {
            for (std::size_t s = first; s < last; ++s) {
                for (std::size_t i = 0; i < pairs; ++i) {
                    ops.push_back({part::pass, s, i, at++, x, values, 0});
                    x = values++;
                }
            }
            return x;
        }

        void node(std::size_t lo, std::size_t hi, std::size_t at, std::size_t x) {
            if (lo == hi) {
                outs[lo] = x;
                return;
            }
            const std::size_t mid   = d::crossover_middle(lo, hi);
            const std::size_t side  = 2 * pairs;
            const std::size_t lows  = at + 1;
            const std::size_t highs = lows + side - 1;
            const std::size_t above = highs + side - 1;
            const std::size_t below = above + pairs * (hi - mid - 1);
            const std::size_t left  = below + pairs * (mid - lo);
            std::size_t       low   = values++;
            std::size_t       high  = values++;
            ops.push_back({part::split, mid, 0, at, x, low, high});
            for (std::size_t j = 1; j < side; ++j) {
                ops.push_back({part::low, mid, j % pairs, lows + j - 1, low, values, 0});
                low = values++;
            }
            low = passes(mid + 1, hi, above, low);
            for (std::size_t j = 1; j < side; ++j) {
                ops.push_back({part::high, mid, j % pairs, highs + j - 1, high, values, 0});
                high = values++;
            }
            high = passes(lo, mid, below, high);
            node(lo, mid, left, low);
            node(mid + 1, hi, left + d::crossover_sections(order, lo, mid), high);
        }
    };

    /// The k words of an order at run time.
    inline std::vector<word> ks_at(std::size_t order) {
        switch (order) {
        case 4:
            return {k_ks<4>.begin(), k_ks<4>.end()};
        case 8:
            return {k_ks<8>.begin(), k_ks<8>.end()};
        case 12:
            return {k_ks<12>.begin(), k_ks<12>.end()};
        case 16:
            return {k_ks<16>.begin(), k_ks<16>.end()};
        default:
            std::abort();
        }
    }

    /// The 1/Q of each pair in double.
    inline std::vector<double> real_ks_at(std::size_t order) {
        std::vector<double> ks;
        for (std::size_t i = 0; i < order / 4; ++i) {
            ks.push_back(d::butterworth_k<double>(order / 2, i));
        }
        return ks;
    }

    /// One section's words in T.
    template <typename T>
    struct four {
        T g, k, a1, a2;
    };

    /// Every crossover's sections' words in the kernel's integers, from each `g`.
    inline std::vector<four<word>> fixed_words(const std::vector<word>& gs, std::size_t order) {
        std::vector<four<word>> out;
        for (const word g : gs) {
            for (const word k : ks_at(order)) {
                const d::svf_pair<word> derived = d::svf_derived(g, k);
                out.push_back({g, k, derived[0], derived[1]});
            }
        }
        return out;
    }

    /// The same integers as numbers, exactly.
    template <typename T>
    std::vector<four<T>> as_numbers(const std::vector<four<word>>& words) {
        std::vector<four<T>> out;
        for (const four<word>& w : words) {
            out.push_back({static_cast<T>(w.g) / T{67108864}, static_cast<T>(w.k) / T{67108864},
                           static_cast<T>(w.a1) / T{1073741824}, static_cast<T>(w.a2) / T{1073741824}});
        }
        return out;
    }

    /// The floating design's words of an exact `g`.
    template <typename T>
    std::vector<four<T>> real_words(const std::vector<double>& gs, std::size_t order) {
        std::vector<four<T>> out;
        for (const double g : gs) {
            for (const double k : real_ks_at(order)) {
                const d::svf_pair<T> derived = d::svf_derived(static_cast<T>(g), static_cast<T>(k));
                out.push_back({static_cast<T>(g), static_cast<T>(k), derived[0], derived[1]});
            }
        }
        return out;
    }

    /// What watches nothing.
    struct unwatched {
        template <typename T>
        void operator()(std::size_t, T, T, T) const noexcept {}
    };

    /// One frame in the kernel's integers: `y` the bands before they are rounded to a sample, in a state's
    /// format. `saw(op, v1, first, second)` is given each section's nodes, `first` and `second` what it hands
    /// on before the joint's limit (the second a split's high side).
    template <typename Watch = unwatched>
    void frame(const walk& t, const std::vector<four<word>>& words, std::vector<value>& ic, value x,
               std::vector<value>& v, value* y, Watch&& saw = {}) {
        v[0] = x;
        for (std::size_t o = 0; o < t.ops.size(); ++o) {
            const op&                 p  = t.ops[o];
            const four<word>&         w  = words[p.split * t.pairs + p.pair];
            d::svf_pair<value>        at = {ic[2 * p.at], ic[2 * p.at + 1]};
            const value               v0 = v[p.from];
            const d::svf_nodes<value> n  = d::svf_advance(w.g, {w.a1, w.a2}, at, v0);
            ic[2 * p.at]                 = at[0];
            ic[2 * p.at + 1]             = at[1];
            switch (p.kind) {
            case part::split:
                v[p.to]      = held(n.v2);
                v[p.to_high] = less<true>(v0, w.k, n);
                saw(o, n.v1, n.v2, v[p.to_high]);
                break;
            case part::low:
                v[p.to] = held(n.v2);
                saw(o, n.v1, n.v2, value{0});
                break;
            case part::high:
                v[p.to] = less<true>(v0, w.k, n);
                saw(o, n.v1, v[p.to], value{0});
                break;
            case part::pass:
                v[p.to] = less<false>(v0, 2 * w.k, n);
                saw(o, n.v1, v[p.to], value{0});
                break;
            }
        }
        for (std::size_t b = 0; b < t.bands; ++b) {
            y[b] = v[t.outs[b]];
        }
    }

    /// The same in a floating type, unlimited, each node as `band_nodes.h` forms it.
    template <typename T, typename Watch = unwatched>
    void frame(const walk& t, const std::vector<four<T>>& words, std::vector<T>& ic, T x, std::vector<T>& v, T* y,
               Watch&& saw = {}) {
        v[0] = x;
        for (std::size_t o = 0; o < t.ops.size(); ++o) {
            const op&                  p  = t.ops[o];
            const four<T>&             w  = words[p.split * t.pairs + p.pair];
            d::svf_pair<T>             at = {ic[2 * p.at], ic[2 * p.at + 1]};
            const T                    v0 = v[p.from];
            const d::two_pole_nodes<T> n  = d::two_pole_tick(w.g, w.k, d::svf_pair<T>{w.a1, w.a2}, at, v0);
            ic[2 * p.at]                  = at[0];
            ic[2 * p.at + 1]              = at[1];
            switch (p.kind) {
            case part::split:
                v[p.to]      = n.low;
                v[p.to_high] = n.high;
                saw(o, n.band, n.low, n.high);
                break;
            case part::low:
                v[p.to] = n.low;
                saw(o, n.band, n.low, T{0});
                break;
            case part::high:
                v[p.to] = n.high;
                saw(o, n.band, n.high, T{0});
                break;
            case part::pass:
                v[p.to] = d::two_pole_allpass(w.k, v0, n);
                saw(o, n.band, v[p.to], T{0});
                break;
            }
        }
        for (std::size_t b = 0; b < t.bands; ++b) {
            y[b] = v[t.outs[b]];
        }
    }

    /// A band's value in a state's format as its Q4.27 sample.
    inline sample as_sample(value x) noexcept {
        const value y = catenae::shift_right(x + (value{1} << (k_below - 1)), k_below);
        return static_cast<sample>(
            std::clamp<value>(y, std::numeric_limits<sample>::min(), std::numeric_limits<sample>::max()));
    }

    /// A corner's word as the designer in float makes it: the tangent in float, then the nearest Q5.26.
    inline float g_of(double cycles) {
        const auto f = static_cast<float>(cycles);
        return f <= 0.25F ? std::tan(3.14159265358979323846F * f)
                          : 1.0F / std::tan(3.14159265358979323846F * (0.5F - f));
    }

    inline word g_word(double cycles) {
        return static_cast<word>(std::nearbyint(static_cast<double>(g_of(cycles)) * 67108864.0));
    }

    /// The exact corner's tangent, to double's precision.
    inline double exact_g(double cycles) {
        const auto f = static_cast<long double>(static_cast<float>(cycles));
        return static_cast<double>(std::tan(3.14159265358979323846264338327950288L * f));
    }

    inline std::vector<double> spread(std::size_t bands, double low, double high) {
        std::vector<double> f;
        for (std::size_t i = 0; i + 1 < bands; ++i) {
            f.push_back(
                bands == 2 ? low : low * std::pow(high / low, static_cast<double>(i) / static_cast<double>(bands - 2)));
        }
        return f;
    }

    inline std::vector<word> g_words(const std::vector<double>& cycles) {
        std::vector<word> g;
        for (const double f : cycles) {
            g.push_back(g_word(f));
        }
        return g;
    }

} // namespace sketch

#endif // CATENAE_SKETCH_CROSSOVER_FIXED_WALK_H
