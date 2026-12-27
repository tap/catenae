// Copyright 2026 Timothy Place

/// @file bounds.cpp
/// @brief The designer's bounds against what they bound, and what a band's own tail is beside the
/// longest band's.
///
/// Throwaway (docs/sketches/multiband). It includes the designer's source, whose functions are private
/// to it, and works each quantity the slow way in `double`: the sum of the norms of a transition's
/// powers a power at a time, a node's response and its derivative over a dense sweep, and the sum of
/// the magnitudes of the impulse response of every end of every band's path. It returns 0 when every
/// bound holds. What it prints README.md quotes.

#include <algorithm>
#include <complex>
#include <cstdio>
#include <vector>

#include "crossover_design.cpp"

namespace sketch {

    namespace detail {

        namespace {

            /// The least and the most a bound is over what it bounds.
            struct ratio {
                double least = 1e300;
                double most  = 0.0;

                void take(double bound, double truth) {
                    least = std::min(least, bound / truth);
                    most  = std::max(most, bound / truth);
                }
            };

            /// The largest singular value of a 2 by 2 matrix.
            double norm_of(double a, double b, double c, double d) {
                const double f = a * a + b * b + c * c + d * d;
                const double e = a * d - b * c;
                return std::sqrt(0.5 * (f + std::sqrt(std::max(0.0, f * f - 4.0 * e * e))));
            }

            /// Every `k` the orders 1 to 16 have, and 2.
            std::vector<double> every_k() {
                std::vector<double> out;
                for (std::size_t n = 2; n <= 16; ++n) {
                    for (std::size_t i = 0; i < butterworth_pairs(n); ++i) {
                        out.push_back(butterworth_k<double>(n, i));
                    }
                }
                out.push_back(2.0);
                return out;
            }

            /// A transition's powers and each node's response, at one `g` and `k`.
            template <typename R>
            void section_bounds(R g, R k, ratio& powers, ratio& sums, ratio& magnitudes, ratio& slopes) {
                const pair<R>               derived = two_pole_derived(g, k);
                const node_mix<R>           low{R{0}, R{0}, R{1}};
                const section_numbers<R>    n  = numbers_of_pair(g, k, derived, low);
                const double                a1 = static_cast<double>(derived[0]);
                const double                a2 = static_cast<double>(derived[1]);
                const double                gd = static_cast<double>(g);
                const std::array<double, 4> step{2.0 * a1 - 1.0, -2.0 * a2, 2.0 * gd * a1, 1.0 - 2.0 * gd * a2};
                std::array<double, 4>       p{1.0, 0.0, 0.0, 1.0};
                double                      sum = 0.0;
                for (int i = 0; i < 4000000; ++i) {
                    const double norm = norm_of(p[0], p[1], p[2], p[3]);
                    sum += norm;
                    if (norm < 1e-9 * sum) {
                        break;
                    }
                    const double bound = std::exp(-static_cast<double>(n.decay) * i)
                                         * std::min(static_cast<double>(n.kappa),
                                                    1.0 + static_cast<double>(n.skew) * i / static_cast<double>(n.rho));
                    powers.take(bound, norm);
                    p = {step[0] * p[0] + step[1] * p[2], step[0] * p[1] + step[1] * p[3],
                         step[2] * p[0] + step[3] * p[2], step[2] * p[1] + step[3] * p[3]};
                }
                sums.take(static_cast<double>(total_of(n.kappa, n.skew, n.away)), sum);

                const std::array<node_mix<R>, 3> mixes = {low, node_mix<R>{R{1}, -k, R{-1}},
                                                          node_mix<R>{R{1}, R{-2} * k, R{0}}};
                const double                     kd    = static_cast<double>(k);
                for (std::size_t which = 0; which < 3; ++which) {
                    const section_numbers<R> m     = numbers_of_pair(g, k, derived, mixes[which]);
                    double                   top   = 0.0;
                    double                   steep = 0.0;
                    for (int i = 0; i <= 6000; ++i) {
                        // x over twelve octaves each side of the corner.
                        const double               x = std::exp2((i - 3000) / 250.0);
                        const std::complex<double> s(0.0, x);
                        const std::complex<double> d = s * s + kd * s + 1.0;
                        const std::complex<double> h =
                            which == 0 ? 1.0 / d : (which == 1 ? s * s / d : (s * s - kd * s + 1.0) / d);
                        const std::complex<double> t = which == 0   ? -(2.0 * s + kd) / (d * d)
                                                       : which == 1 ? (kd * s * s + 2.0 * s) / (d * d)
                                                                    : 2.0 * kd * (s * s - 1.0) / (d * d);
                        top                          = std::max(top, std::abs(h));
                        steep = std::max(steep, std::abs(t) * (1.0 + gd * gd * x * x) / (2.0 * gd));
                    }
                    magnitudes.take(static_cast<double>(m.most), top);
                    slopes.take(static_cast<double>(m.slope), steep);
                }
            }

            /// A path's sections, for the shape the longest path is worked of.
            template <typename R>
            using storage = std::vector<section_numbers<R>>;

            /// The path of band `band` over the crossovers `g`, as `numbers_for` walks it, its sections in
            /// `held`, which holds as many as the header says the longest path has and is checked to.
            template <typename R>
            path<R> path_of(const std::vector<R>& g, std::size_t order, std::size_t band, storage<R>& held) {
                held.assign(sketch::crossover_path_sections(g.size() + 1, order), section_numbers<R>{});
                path<R>     p{held.data()};
                std::size_t lo = 0;
                std::size_t hi = g.size();
                while (lo < hi) {
                    const std::size_t mid  = tree_middle(lo, hi);
                    const bool        high = band > mid;
                    side_of(p, g[mid], order, true, high);
                    for (std::size_t s = high ? lo : mid + 1; s < (high ? mid : hi); ++s) {
                        allpass_of(p, g[s], order);
                    }
                    (high ? lo : hi) = high ? mid + 1 : mid;
                }
                return p;
            }

            /// One section of a path run in double: its words and its memory.
            struct runner {
                bool         one_pole;
                double       g;
                double       k;
                int          node; // 0 the low, 1 the high, 2 the all-pass
                pair<double> ic{};

                double operator()(double x) {
                    if (one_pole) {
                        const auto n = one_pole_tick(one_pole_derived(g), ic[0], x);
                        return node == 0 ? n.low : (node == 1 ? n.high : one_pole_allpass(n));
                    }
                    const auto n = two_pole_tick(g, k, two_pole_derived(g, k), ic, x);
                    return node == 0 ? n.low : (node == 1 ? n.high : two_pole_allpass(k, x, n));
                }
            };

            /// The same path as sections to run.
            std::vector<runner> runners_of(const std::vector<double>& g, std::size_t order, std::size_t band) {
                std::vector<runner> out;
                std::size_t         lo = 0;
                std::size_t         hi = g.size();
                while (lo < hi) {
                    const std::size_t mid  = tree_middle(lo, hi);
                    const bool        high = band > mid;
                    for (std::size_t j = 0; j < side_count(order, true); ++j) {
                        const plan_section what = side_section(order, true, j);
                        out.push_back({what.one_pole, g[mid], what.one_pole ? 0.0 : plan_k<double>(order, what.pair),
                                       high ? 1 : 0});
                    }
                    for (std::size_t s = high ? lo : mid + 1; s < (high ? mid : hi); ++s) {
                        for (std::size_t a = 0; a < allpass_count(order); ++a) {
                            const plan_section what = allpass_section(order, a);
                            out.push_back(
                                {what.one_pole, g[s], what.one_pole ? 0.0 : plan_k<double>(order, what.pair), 2});
                        }
                    }
                    (high ? lo : hi) = high ? mid + 1 : mid;
                }
                return out;
            }

            /// Every end of every band's path: `gain_of` against the sum of that end's impulse response.
            void path_bounds(std::size_t splits, std::size_t order, double lowest, double spacing, ratio& gains) {
                std::vector<double> g;
                for (std::size_t s = 0; s < splits; ++s) {
                    g.push_back(sketch::g_of(lowest * std::pow(spacing, static_cast<double>(s)) / 48000.0));
                }
                for (std::size_t band = 0; band <= splits; ++band) {
                    storage<double>           held;
                    const path<double>        p     = path_of(g, order, band, held);
                    const std::vector<runner> all   = runners_of(g, order, band);
                    double                    most  = 1.0;
                    double                    slope = 0.0;
                    for (std::size_t first = p.count; first-- > 0;) {
                        slope = slope * p.sections[first].most + p.sections[first].slope * most;
                        most *= p.sections[first].most;
                        std::vector<runner> run(all.begin() + static_cast<std::ptrdiff_t>(first), all.end());
                        double              sum = 0.0;
                        for (int n = 0; n < 20000; ++n) {
                            double x = n == 0 ? 1.0 : 0.0;
                            for (runner& r : run) {
                                x = r(x);
                            }
                            sum += std::fabs(x);
                        }
                        gains.take(gain_of(most, slope), sum);
                    }
                }
            }

            /// The longest band's tails over the highest band's, over layouts, at one order.
            template <typename R>
            void bands_apart(std::size_t order, double& exact, double& practical) {
                for (std::size_t splits = 1; splits <= 9; ++splits) {
                    for (const double lowest : {20.0, 100.0, 1000.0}) {
                        for (const double spacing : {1.26, 2.0, 3.0}) {
                            if (lowest * std::pow(spacing, static_cast<double>(splits - 1)) > 23000.0) {
                                continue;
                            }
                            std::vector<R> g;
                            for (std::size_t s = 0; s < splits; ++s) {
                                g.push_back(sketch::g_of(
                                    static_cast<R>(lowest * std::pow(spacing, static_cast<double>(s)) / 48000.0)));
                            }
                            std::size_t e      = 0;
                            std::size_t q      = 0;
                            std::size_t last_e = 0;
                            std::size_t last_q = 0;
                            for (std::size_t band = 0; band <= splits; ++band) {
                                storage<R>    held;
                                const path<R> p = path_of(g, order, band, held);
                                last_e          = tail_for(p.sections, p.count, k_range_nepers<R> - std::log(p.least));
                                last_q          = tail_for(p.sections, p.count, k_practical_nepers<R>);
                                e               = std::max(e, last_e);
                                q               = std::max(q, last_q);
                            }
                            exact     = std::max(exact, static_cast<double>(e) / static_cast<double>(last_e));
                            practical = std::max(practical, static_cast<double>(q) / static_cast<double>(last_q));
                        }
                    }
                }
            }

            /// `growth` with no scale, in `double`, which holds every value it has here.
            template <typename R>
            double growth_plain(const path<R>& p, double n) {
                double drive  = 0.0;
                double radius = 0.0;
                double worst  = 0.0;
                for (std::size_t i = 0; i < p.count; ++i) {
                    const section_numbers<R>& s   = p.sections[i];
                    const double              rho = static_cast<double>(s.rho);
                    const double              kap =
                        std::min(static_cast<double>(s.kappa), 1.0 + static_cast<double>(s.skew) * n / rho);
                    const double top  = std::max(rho, radius);
                    const double gap  = std::fabs(rho - radius);
                    const double conv = (gap * n <= top ? n : top / gap) / top;
                    const double mine = kap * (1.0 + static_cast<double>(s.b) * drive * conv);
                    drive             = static_cast<double>(s.c) * mine + static_cast<double>(s.d) * drive;
                    radius            = top;
                    worst             = std::max(worst, mine);
                }
                return std::log(worst);
            }

            /// Every section's held level through the sections after it, each path's gain worked afresh.
            template <typename R>
            double held_plain(const path<R>& p) {
                double sum = 0.0;
                for (std::size_t i = 0; i < p.count; ++i) {
                    double most  = 1.0;
                    double slope = 0.0;
                    for (std::size_t j = i + 1; j < p.count; ++j) {
                        slope = slope * static_cast<double>(p.sections[j].most)
                                + static_cast<double>(p.sections[j].slope) * most;
                        most *= static_cast<double>(p.sections[j].most);
                    }
                    sum += static_cast<double>(p.sections[i].held) * (most + std::sqrt(k_pi<double> * most * slope));
                }
                return sum;
            }

            /// The two in the designer's type against these, over every order and 2 to 16 bands by octaves
            /// and thirds: the largest difference of a growth, in nepers, the largest growth, and the
            /// largest departure of a held level's quotient from 1.
            template <typename R>
            void long_paths(double& nepers, double& largest, double& level) {
                for (std::size_t order = 1; order <= 16; ++order) {
                    for (std::size_t splits = 1; splits <= 15; ++splits) {
                        for (const double spacing : {1.26, 1.55}) {
                            std::vector<R> g;
                            for (std::size_t s = 0; s < splits; ++s) {
                                g.push_back(sketch::g_of(
                                    static_cast<R>(40.0 * std::pow(spacing, static_cast<double>(s)) / 48000.0)));
                            }
                            for (std::size_t band = 0; band <= splits; ++band) {
                                storage<R>    held;
                                const path<R> p = path_of(g, order, band, held);
                                for (const double n : {100.0, 10000.0, 1000000.0}) {
                                    const double plain = growth_plain(p, n);
                                    nepers  = std::max(nepers, std::fabs(static_cast<double>(growth(p.sections, p.count,
                                                                                                    static_cast<R>(n)))
                                                                         - plain));
                                    largest = std::max(largest, plain);
                                }
                                level = std::max(level, std::fabs(static_cast<double>(p.held()) / held_plain(p) - 1.0));
                            }
                        }
                    }
                }
            }

            /// Whether the longest of the bands' paths, walked, is what `crossover_path_sections()` says, at
            /// every order and every count of bands to 16; and the longest a design in R that fits holds.
            template <typename R>
            bool longest_paths(const char* what, std::size_t words_and_numbers) {
                bool        ok    = true;
                std::size_t most  = 0;
                std::size_t at[2] = {0, 0};
                for (std::size_t order = 1; order <= 16; ++order) {
                    for (std::size_t splits = 1; splits <= 15; ++splits) {
                        std::vector<R> g;
                        for (std::size_t s = 0; s < splits; ++s) {
                            g.push_back(sketch::g_of(static_cast<R>(0.01 + 0.03 * static_cast<double>(s))));
                        }
                        const std::size_t said    = sketch::crossover_path_sections(splits + 1, order);
                        std::size_t       longest = 0;
                        // Counted before any is stored past the end: a walk of the plan alone.
                        for (std::size_t band = 0; band <= splits; ++band) {
                            std::size_t count = 0;
                            std::size_t lo    = 0;
                            std::size_t hi    = splits;
                            while (lo < hi) {
                                const std::size_t mid = tree_middle(lo, hi);
                                count += side_count(order, true)
                                         + allpass_count(order) * (band > mid ? mid - lo : hi - mid - 1);
                                (band > mid ? lo : hi) = band > mid ? mid + 1 : mid;
                            }
                            longest = std::max(longest, count);
                            ok      = ok && count <= said;
                            if (count <= said) {
                                storage<R> held;
                                ok = ok && path_of(g, order, band, held).count == count;
                            }
                        }
                        ok = ok && longest == said;
                        if (splits * plan_words(order, true) * sizeof(R) + words_and_numbers <= 512 && longest > most) {
                            most  = longest;
                            at[0] = order;
                            at[1] = splits + 1;
                        }
                    }
                }
                std::printf("  %-6s  %zu sections, order %zu at %zu bands\n", what, most, at[0], at[1]);
                return ok;
            }

            template <typename R>
            bool sections(const char* what) {
                ratio powers;
                ratio sums;
                ratio magnitudes;
                ratio slopes;
                for (const double k : every_k()) {
                    for (double g = 1e-3; g < 700.0; g *= 1.7) {
                        section_bounds(static_cast<R>(g), static_cast<R>(k), powers, sums, magnitudes, slopes);
                    }
                }
                std::printf(
                    "a section, %s: bound over measured, least and most, every k of the orders and 2, g from 0.001 to 700\n"
                    "  a power's norm                       %.4f  %.3g\n"
                    "  the powers' norms summed             %.4f  %.3g\n"
                    "  a node's largest magnitude           %.4f  %.3g\n"
                    "  its derivative's largest magnitude   %.4f  %.3g\n",
                    what, powers.least, powers.most, sums.least, sums.most, magnitudes.least, magnitudes.most,
                    slopes.least, slopes.most);
                // A bound that is met is met to the rounding of the words it is worked from. A power's is
                // an exponential of its count of frames, so its rounding grows with them: a part in 400 in
                // float here, for which `tail_for` adds its part in 1,024 of the frames.
                const double floor = sizeof(R) == 4 ? 0.9999 : 0.999999;
                return powers.least > (sizeof(R) == 4 ? 0.995 : floor) && sums.least > floor && magnitudes.least > floor
                       && slopes.least > floor;
            }

        } // namespace

    } // namespace detail

} // namespace sketch


int main() {
    using namespace sketch::detail;
    bool ok = sections<double>("double");
    ok      = sections<float>("float") && ok;

    std::printf(
        "\nevery end of every band's path: the sum of its impulse response's magnitudes, bound over measured, least and\n"
        "most, over 1, 3 and 7 crossovers, from 200 Hz by thirds of an octave and by octaves (48 kHz)\n");
    for (std::size_t order = 1; order <= 16; ++order) {
        ratio gains;
        for (const std::size_t splits : {std::size_t{1}, std::size_t{3}, std::size_t{7}}) {
            path_bounds(splits, order, 200.0, 1.26, gains);
            path_bounds(splits, order, 200.0, 2.0, gains);
        }
        std::printf("  order %2lu  %8.3f  %.3g\n", static_cast<unsigned long>(order), gains.least, gains.most);
        ok = ok && gains.least >= 1.0;
    }

    std::printf(
        "\nthe running sums of a path against the same with no scale, in double, orders 1 to 16 and 2 to 16 bands: the\n"
        "largest difference of a growth's logarithm, the largest such logarithm (float's largest value is at 88.7), and\n"
        "the largest departure of a residue's sum from every section's added afresh\n");
    for (const bool wide : {false, true}) {
        double nepers  = 0.0;
        double largest = 0.0;
        double level   = 0.0;
        if (wide) {
            long_paths<double>(nepers, largest, level);
        }
        else {
            long_paths<float>(nepers, largest, level);
        }
        std::printf("  %-6s  %.2g nepers, of %.1f; %.2g\n", wide ? "double" : "float", nepers, largest, level);
        ok = ok && nepers < 1e-2 && level < 1e-3;
    }

    std::printf(
        "\nthe longest band's tail over the highest band's, the most over 2 to 10 bands, from 20, 100 and 1000 Hz by\n"
        "1.26, 2 and 3 (to 23 kHz): exact and practical, float then double\n");
    for (std::size_t order = 1; order <= 16; ++order) {
        double fe = 0.0;
        double fp = 0.0;
        double de = 0.0;
        double dp = 0.0;
        bands_apart<float>(order, fe, fp);
        bands_apart<double>(order, de, dp);
        std::printf("  order %2lu  %7.3f %7.3f    %7.3f %7.3f\n", static_cast<unsigned long>(order), fe, fp, de, dp);
    }
    std::printf(
        "\nthe longest band's path, walked, against crossover_path_sections() at every order and 2 to 16 bands, and the\n"
        "longest a design of 512 bytes or less holds\n");
    ok = longest_paths<float>("float", sizeof(catenae::svf_numbers)) && ok;
    ok = longest_paths<double>("double", sizeof(catenae::svf_numbers)) && ok;
    std::printf("\n%s\n", ok ? "every bound holds" : "a bound does NOT hold");
    return ok ? 0 : 1;
}
