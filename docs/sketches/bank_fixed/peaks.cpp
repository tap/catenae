// Copyright 2026 Timothy Place

/// @file peaks.cpp
/// @brief How large a bank's nodes get, for an input of peak 1: at rest, as a design is set, and by turns.
///
/// Throwaway (docs/sketches/bank_fixed). A figure is the sum of the magnitudes of the weights every input frame has
/// in the node, which some input reaches: the worst input for that design or that move, in double over the design's
/// own numbers. A state is the larger of a section's two; a joint is what a section hands on, `m1 v1`; the port is
/// the band. Over designs and moves it is the largest a search met, and no bound.
///
///   peaks rest           by Q, the most over the corners, of either split of a pair's scale, and with the scale
///                        ahead of each section
///   peaks corners        the Qs whose states and joints an input of full scale leaves within the limits, by corner
///   peaks moves FIT RAMP EVERY HIGH QLOW QHIGH SEED TRIES
///                        the largest move found, from a centre and a Q to others, one step (RAMP 0) or over RAMP
///                        frames, once (EVERY 0) or by turns every EVERY frames; centres to HIGH of the rate; FIT is
///                        how a band is read, edges or centre
///   peaks direct FIT HIGH QLOW QHIGH SEED TRIES   one step of bank.h's other form, `direct`
///   peaks rule FIT FROM HIGH SEED TRIES   the same where a far move, that leaves a centre of FROM of the rate or
///                                         above, is made by section 10.3's three rules
///   peaks forward        the transposed filter those use, against the filter

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include "design.h"

namespace {

    using catenae::band_fit;
    using sketch::section;
    using sketch::split;
    using list = std::vector<section<double>>;

    constexpr std::size_t k_nodes = 12; ///< 8 states, 3 joints and the port

    struct most {
        double state = 0.0, joint = 0.0, port = 0.0;
        double before = 0.0, handed = 0.0; ///< a state and what a section takes, its scale ahead of it
        void   see(const most& o) {
            state  = std::max(state, o.state);
            joint  = std::max(joint, o.joint);
            port   = std::max(port, o.port);
            before = std::max(before, o.before);
            handed = std::max(handed, o.handed);
        }
        double of(int kind) const {
            return kind == 0 ? state : (kind == 1 ? joint : port);
        }
    };

    struct ran {
        double g, k, m, a1, a2;
    };

    ran run_of(double g, double k, double m) {
        const double a1 = 1.0 / (1.0 + g * (g + k));
        return {g, k, m, a1, g * a1};
    }

    /// One design at rest, by its impulse response.
    most at_rest(const list& s) {
        std::array<ran, 4>                   w{};
        std::array<std::array<double, 2>, 4> ic{};
        std::array<std::array<double, 3>, 4> sum{};
        for (std::size_t i = 0; i < s.size(); ++i) {
            w[i] = run_of(s[i].g, s[i].k, s[i].m1);
        }
        for (std::size_t n = 0; n < 40000000; ++n) {
            double v = n == 0 ? 1.0 : 0.0;
            for (std::size_t i = 0; i < s.size(); ++i) {
                const double v1 = w[i].a1 * ic[i][0] + w[i].a2 * (v - ic[i][1]);
                ic[i][0]        = 2.0 * v1 - ic[i][0];
                ic[i][1]        = ic[i][1] + 2.0 * w[i].g * v1;
                v               = w[i].m * v1;
                sum[i][0] += std::fabs(ic[i][0]);
                sum[i][1] += std::fabs(ic[i][1]);
                sum[i][2] += std::fabs(v);
            }
            if (n % 1024 == 1023) {
                bool done = true;
                for (std::size_t i = 0; i < s.size(); ++i) {
                    // A state falls by e over Q / (pi f) frames, so what is left is within that many of it.
                    const double frames = 2.0 / (w[i].k * std::min(w[i].g, 1.0 / w[i].g)) + 1.0;
                    done =
                        done
                        && (std::fabs(ic[i][0]) + std::fabs(ic[i][1])) * frames < 1e-6 * std::max(sum[i][0], sum[i][1]);
                }
                if (done) {
                    break;
                }
            }
        }
        most out;
        for (std::size_t i = 0; i < s.size(); ++i) {
            const double state                        = std::max(sum[i][0], sum[i][1]);
            out.state                                 = std::max(out.state, state);
            out.before                                = std::max(out.before, state * w[i].m);
            out.handed                                = std::max(out.handed, w[i].m * (i == 0 ? 1.0 : sum[i - 1][2]));
            (i + 1 < s.size() ? out.joint : out.port) = std::max(i + 1 < s.size() ? out.joint : out.port, sum[i][2]);
        }
        return out;
    }

    const std::vector<double> k_corners = {0.001, 0.003, 0.01, 0.03,   0.1,  0.2,  0.25,
                                           0.3,   0.35,  0.4,  0.4167, 0.45, 0.48, 0.489};

    void rest() {
        for (const band_fit fit : {band_fit::centre, band_fit::edges}) {
            for (const split how : {split::corners, split::even}) {
                std::printf(
                    "\nat rest, read by the %s, a pair's scale %s: the most over 14 centres from 0.001 to 0.489 of the rate\n",
                    fit == band_fit::centre ? "centre" : "edges",
                    how == split::even ? "even, d on each" : "as float has it, d r and d / r");
                std::printf("%8s %8s %8s | %9s %9s %7s | %9s %9s | %s\n", "sections", "Q", "designs", "state", "joint",
                            "port", "ahead:", "into one", "designs whose words do not hold");
                for (int count = 1; count <= 4; ++count) {
                    for (const double q :
                         {0.0625, 0.1, 0.2, 0.35, 0.7, 1.41, 4.32, 10.0, 20.0, 38.0, 50.0, 70.0, 100.0}) {
                        most out;
                        int  made = 0, refused = 0;
                        for (const double f : k_corners) {
                            const list s = sketch::design<double>(f, q, fit, count, how);
                            if (!sketch::holds(s)) {
                                ++refused;
                                continue;
                            }
                            ++made;
                            out.see(at_rest(s));
                        }
                        if (made != 0) {
                            std::printf("%8d %8.4g %8d | %9.2f %9.2f %7.3f | %9.2f %9.2f | %d\n", count, q, made,
                                        out.state, out.joint, out.port, out.before, out.handed, refused);
                        }
                        else {
                            std::printf("%8d %8.4g %8d |\n", count, q, made);
                        }
                    }
                }
            }
        }
    }

    const char* name_of(band_fit fit) {
        return fit == band_fit::centre ? "centre" : "edges";
    }

    void corners() {
        const std::vector<double> qs = {0.0625, 0.1, 0.2, 0.35, 0.7, 1,  1.41, 2,  3,  4.32, 6,  8,
                                        10,     15,  20,  25,   30,  38, 50,   60, 70, 80,   90, 100};
        struct limit {
            const char* name;
            double      state, joint;
        };
        const limit limits[] = {{"q31, or Q4.27 at 16.0", 180, 64}, {"Q4.27 at 1.0", 2880, 1024}, {"q15", 45, 16}};
        const std::pair<band_fit, bool> ways[] = {
            {band_fit::edges, false}, {band_fit::centre, false}, {band_fit::centre, true}};
        for (const auto& [fit, ahead] : ways) {
            for (const limit& l : limits) {
                std::printf(
                    "\nread by the %s, %s, the scale %s its section, a pair's even: of 24 Qs from 1/16 to 100, the least and the greatest that keep states "
                    "and joints within %g and %g; * where that is every one the words hold, - where none is\n",
                    name_of(fit), l.name, ahead ? "ahead of" : "after", l.state, l.joint);
                std::printf("%8s", "sections");
                for (const double f : k_corners) {
                    std::printf(" %11.4g", f);
                }
                std::printf("\n");
                for (int count = 1; count <= 4; ++count) {
                    std::printf("%8d", count);
                    for (const double f : k_corners) {
                        double low = 0.0, best = 0.0;
                        bool   all = true;
                        for (const double q : qs) {
                            const list s = sketch::design<double>(f, q, fit, count, split::even);
                            if (!sketch::holds(s)) {
                                continue;
                            }
                            const most m = at_rest(s);
                            if ((ahead ? m.before : m.state) > l.state || (ahead ? m.handed : m.joint) > l.joint) {
                                all = false;
                                continue;
                            }
                            low  = low == 0.0 ? q : low;
                            best = q;
                        }
                        char text[32];
                        std::snprintf(text, sizeof text, best == 0.0 ? "-" : "%.3g-%.3g%s", low, best, all ? "*" : "");
                        std::printf(" %11s", text);
                    }
                    std::printf("\n");
                }
            }
        }
    }

    // --- Moves ---------------------------------------------------------------------------------

    struct move {
        std::array<double, 4> x; ///< ln f and ln Q of the design left, and of the one gone to
    };

    struct how_moved {
        band_fit    fit;
        std::size_t ramp, every;
        double      high, q_low, q_high;
        bool        direct = false; ///< bank.h's other form
    };

    using words_of_all = std::array<ran, 4>;

    words_of_all runs_of(const list& l) {
        words_of_all out{};
        for (std::size_t s = 0; s < l.size(); ++s) {
            out[s] = run_of(l[s].g, l[s].k, l[s].m1);
        }
        return out;
    }

    /// The words of a frame of a ramp from one design to another, `left` of it to go.
    words_of_all between(const list& from, const list& to, double left) {
        words_of_all now{};
        for (std::size_t s = 0; s < to.size(); ++s) {
            now[s] = run_of(to[s].g + (from[s].g - to[s].g) * left, to[s].k + (from[s].k - to[s].k) * left,
                            to[s].m1 + (from[s].m1 - to[s].m1) * left);
        }
        return now;
    }

    /// The frames a memory of these designs lasts, near enough.
    double lasting(const list& l) {
        double frames = 0.0;
        for (const section<double>& s : l) {
            frames = std::max(frames, 2.0 / (s.k * std::min(s.g, 1.0 / s.g)) + 1.0);
        }
        return frames;
    }

    /// The most of each node at frame `n`, by the transposed filter run back from it: `at(j)` gives the words of
    /// frame `j`, the move made at frame 0, and `frames` is what a memory lasts.
    template <typename F>
    std::array<double, k_nodes> weights(std::size_t count, std::size_t n, double frames, F&& at) {
        std::array<std::array<double, k_nodes>, 4> w1{}, w2{};
        std::array<double, k_nodes>                sum{};
        for (std::size_t s = 0; s < count; ++s) {
            w1[s][2 * s]     = 1.0;
            w2[s][2 * s + 1] = 1.0;
        }
        for (std::size_t t = 0; t < 4000000; ++t) {
            const words_of_all          w = at(static_cast<std::ptrdiff_t>(n) - 1 - static_cast<std::ptrdiff_t>(t));
            std::array<double, k_nodes> out{};
            for (std::size_t s = count; s-- > 0;) {
                if (t == 0) {
                    out[s + 1 == count ? 11 : 8 + s] = 1.0;
                }
                const ran& r = w[s];
                for (std::size_t i = 0; i < k_nodes; ++i) {
                    const double c = 2.0 * w1[s][i] + 2.0 * r.g * w2[s][i] + r.m * out[i];
                    w1[s][i]       = r.a1 * c - w1[s][i];
                    w2[s][i]       = w2[s][i] - r.a2 * c;
                    out[i]         = r.a2 * c;
                }
            }
            for (std::size_t i = 0; i < k_nodes; ++i) {
                sum[i] += std::fabs(out[i]);
            }
            if (t % 256 == 255 && t > n) {
                bool done = true;
                for (std::size_t i = 0; i < k_nodes; ++i) {
                    double still_there = 0.0;
                    for (std::size_t s = 0; s < count; ++s) {
                        still_there = std::max(still_there, std::fabs(w1[s][i]) + std::fabs(w2[s][i]));
                    }
                    done = done && still_there * std::min(frames, 200.0) <= 1e-3 * sum[i];
                }
                if (done) {
                    break;
                }
            }
        }
        return sum;
    }

    most most_of(const std::array<double, k_nodes>& sum) {
        most out;
        for (std::size_t i = 0; i < 8; ++i) {
            out.state = std::max(out.state, sum[i]);
        }
        out.joint = std::max({sum[8], sum[9], sum[10]});
        out.port  = sum[11];
        return out;
    }

    /// The same of the difference equation's joints and port, `n` frames after a step from `a` to `b`: each section's
    /// output by the recursion of the weights its later outputs and the next section's have.
    most direct_most(const list& a, const list& b, std::size_t n) {
        struct equation {
            double b, c1, c2;
        };
        const auto of = [](const list& l) {
            std::array<equation, 4> out{};
            for (std::size_t s = 0; s < l.size(); ++s) {
                const double a1 = 1.0 / (1.0 + l[s].g * (l[s].g + l[s].k));
                out[s]          = {l[s].m1 * l[s].g * a1, 2.0 - 2.0 * l[s].g * (l[s].k + 2.0 * l[s].g) * a1,
                                   1.0 - 2.0 * l[s].g * l[s].k * a1};
            }
            return out;
        };
        const auto   was = of(a), is = of(b);
        const double frames = std::min(std::max(lasting(a), lasting(b)), 200.0);
        most         top;
        for (std::size_t node = 0; node < a.size(); ++node) {
            std::array<std::array<double, 2>, 5> w{}; // each output's weight one and two frames later
            double                               sum = 0.0;
            for (std::size_t t = 0; t < 4000000; ++t) {
                const auto at = [&](std::size_t later) -> const std::array<equation, 4>& {
                    return t < n + later ? is : was;
                };
                std::array<double, 5> now{};
                for (std::size_t s = node + 1; s-- > 0;) {
                    now[s + 1] =
                        (t == 0 && s == node ? 1.0 : 0.0) + at(1)[s].c1 * w[s + 1][0] - at(2)[s].c2 * w[s + 1][1];
                    if (s < node) {
                        now[s + 1] += at(0)[s + 1].b * now[s + 2] - at(2)[s + 1].b * w[s + 2][1];
                    }
                }
                sum += std::fabs(at(0)[0].b * now[1] - at(2)[0].b * w[1][1]);
                double left = 0.0;
                for (std::size_t s = 1; s < 5; ++s) {
                    w[s] = {now[s], w[s][0]};
                    left = std::max(left, std::fabs(w[s][0]) + std::fabs(w[s][1]));
                }
                if (t % 256 == 255 && t > n && left * frames <= 1e-3 * sum) {
                    break;
                }
            }
            (node + 1 == a.size() ? top.port : top.joint) = std::max(node + 1 == a.size() ? top.port : top.joint, sum);
        }
        return top;
    }

    /// A move from `a`, at rest or one of the two set by turns, to `b`, `n` frames after it.
    most worst(const list& a, const list& b, const how_moved& how, std::size_t n) {
        if (how.direct) {
            return direct_most(a, b, n);
        }
        const std::array<words_of_all, 2> still  = {runs_of(b), runs_of(a)};
        const auto                        length = static_cast<std::ptrdiff_t>(how.ramp);
        return most_of(weights(a.size(), n, std::max(lasting(a), lasting(b)), [&](std::ptrdiff_t j) {
            std::size_t side = 0;
            if (j < 0) {
                side = 1;
                if (how.every != 0) {
                    const auto back = static_cast<std::size_t>(-j - 1) / how.every;
                    side            = 1 - back % 2;
                    j += static_cast<std::ptrdiff_t>((back + 1) * how.every);
                }
                else {
                    j = length;
                }
            }
            return j + 1 < length ? between(side == 0 ? a : b, side == 0 ? b : a,
                                            static_cast<double>(length - 1 - j) / static_cast<double>(length))
                                  : still[side];
        }));
    }

    struct tried {
        double      value = 0.0;
        std::size_t n     = 1;
    };

    /// The largest over the frames after a move: a frame in each ratio of 1.45, and where that comes near `near`, the
    /// frames about the best of them.
    tried try_move(const move& m, int count, int kind, const how_moved& how, double near) {
        const list a = sketch::design<double>(std::exp(m.x[0]), std::exp(m.x[1]), how.fit, count, split::even);
        const list b = sketch::design<double>(std::exp(m.x[2]), std::exp(m.x[3]), how.fit, count, split::even);
        if (!sketch::holds(a) || !sketch::holds(b)) {
            return {};
        }
        tried             out;
        const auto        last  = static_cast<std::size_t>(1.0 / std::exp(m.x[2])) + how.ramp;
        const std::size_t until = how.every != 0 ? std::min(last, how.every) : last;
        const auto        look  = [&](double n) {
            const auto   frame = static_cast<std::size_t>(std::min(std::max(n, 1.0), static_cast<double>(until)));
            const double v = worst(a, b, how, frame).of(kind);
            if (v > out.value) {
                out = {v, frame};
            }
        };
        for (double n = 1.0; static_cast<std::size_t>(n) <= until; n = std::max(n + 1.0, n * 1.45)) {
            look(n);
        }
        look(static_cast<double>(until));
        if (out.value > 0.7 * near) {
            for (double ratio = 1.2; ratio > 1.01; ratio = std::sqrt(ratio)) {
                const auto at = static_cast<double>(out.n);
                look(at * ratio + 0.5);
                look(at / ratio);
            }
        }
        return out;
    }

    void moves(const how_moved& how, unsigned seed, int tries) {
        std::printf(
            "read by the %s, %s%s, %s, centres to %g of the rate, Q %g to %g, %d tries and three climbs a node\n",
            name_of(how.fit), how.direct ? "the difference equation, " : "",
            how.ramp == 0 ? "a step" : ("over " + std::to_string(how.ramp) + " frames").c_str(),
            how.every == 0 ? "once" : ("by turns every " + std::to_string(how.every)).c_str(), how.high, how.q_low,
            how.q_high, tries);
        const std::array<double, 2> low  = {std::log(0.0004167), std::log(how.q_low)};
        const std::array<double, 2> high = {std::log(how.high), std::log(how.q_high)};
        for (int count = 1; count <= 4; ++count) {
            for (int kind = 0; kind < 3; ++kind) {
                if ((kind == 1 && count == 1) || (kind == 0 && how.direct)) {
                    continue;
                }
                std::mt19937_64                        draw(seed);
                std::uniform_real_distribution<double> unit(0.0, 1.0);
                std::array<std::pair<tried, move>, 3>  best{};
                const auto                             keep = [&](const tried& t, const move& m) {
                    for (std::size_t i = 0; i < best.size(); ++i) {
                        if (t.value > best[i].first.value) {
                            for (std::size_t j = best.size() - 1; j > i; --j) {
                                best[j] = best[j - 1];
                            }
                            best[i] = {t, m};
                            return;
                        }
                    }
                };
                for (int i = 0; i < tries; ++i) {
                    move m{};
                    for (std::size_t j = 0; j < 4; ++j) {
                        double u = unit(draw);
                        // Half of them near an end, where the largest are.
                        u      = unit(draw) < 0.5 ? (u < 0.5 ? 0.1 * u : 1.0 - 0.1 * (1.0 - u)) : u;
                        m.x[j] = low[j % 2] + (high[j % 2] - low[j % 2]) * u;
                    }
                    keep(try_move(m, count, kind, how, best.back().first.value), m);
                }
                std::printf("%d section%s, the largest %-5s:", count, count == 1 ? " " : "s",
                            kind == 0 ? "state" : (kind == 1 ? "joint" : "port"));
                std::pair<tried, move> top{};
                for (auto& [t, m] : best) {
                    double reach = 0.15;
                    for (int i = 0; i < tries / 3; ++i) {
                        move next = m;
                        for (std::size_t j = 0; j < 4; ++j) {
                            if (unit(draw) < 0.6) {
                                next.x[j] += (high[j % 2] - low[j % 2]) * reach * (2.0 * unit(draw) - 1.0);
                                next.x[j] = std::min(high[j % 2], std::max(low[j % 2], next.x[j]));
                            }
                        }
                        const tried to = try_move(next, count, kind, how, t.value);
                        if (to.value > t.value) {
                            t = to;
                            m = next;
                        }
                        else {
                            reach = std::max(0.002, reach * 0.93);
                        }
                    }
                    std::printf(" %.4g", t.value);
                    if (t.value > top.first.value) {
                        top = {t, m};
                    }
                }
                std::printf("; %.4g from %.4g at Q %.3g to %.4g at Q %.3g, %zu frames on\n", top.first.value,
                            std::exp(top.second.x[0]), std::exp(top.second.x[1]), std::exp(top.second.x[2]),
                            std::exp(top.second.x[3]), top.first.n);
                std::fflush(stdout);
            }
        }
    }

    // --- A far move made as section 10.3 of the design says ------------------------------------------

    /// A move in 16 designs even in the logarithms, each ramped to over 480 frames, or longer where the Q or the
    /// centre falls, so that the whole lasts the sharper Q over the lower centre.
    void rule(band_fit fit, double from, double top_centre, unsigned seed, int tries) {
        std::printf(
            "\nread by the %s: sixteen designs even in the logarithms of the centre and of Q, each ramped to over 480 frames or more, the whole at "
            "least the sharper Q over the lower centre where either falls: the largest port found, for an input of peak 1; "
            "centres to %g of the rate, the one it leaves from %g, Q 0.35 to 20, %d tries and three climbs\n",
            name_of(fit), top_centre, from, tries);
        const std::array<double, 4> low  = {std::log(from), std::log(0.35), std::log(0.0004167), std::log(0.35)};
        const std::array<double, 2> high = {std::log(top_centre), std::log(20.0)};
        for (int count = 1; count <= 4; ++count) {
            std::mt19937_64                        draw(seed);
            std::uniform_real_distribution<double> unit(0.0, 1.0);
            const auto                             play = [&](const move& m) {
                std::vector<list>         designs;
                std::vector<words_of_all> still;
                double                    frames = 0.0;
                for (int i = 0; i <= 16; ++i) {
                    const double u = i / 16.0;
                    designs.push_back(sketch::design<double>(std::exp(m.x[0] + (m.x[2] - m.x[0]) * u),
                                                                                         std::exp(m.x[1] + (m.x[3] - m.x[1]) * u), fit, count,
                                                                                         split::even));
                    still.push_back(runs_of(designs.back()));
                    frames = std::max(frames, lasting(designs.back()));
                }
                double length = 480.0;
                if (m.x[2] < m.x[0] || m.x[3] < m.x[1]) {
                    length = std::max(length, std::exp(std::max(m.x[1], m.x[3]) - std::min(m.x[0], m.x[2])) / 16.0);
                }
                const auto each = static_cast<std::ptrdiff_t>(std::ceil(length));
                most       top;
                double     at_frame = 0.0;
                const auto words    = [&](std::ptrdiff_t j) {
                    if (j < 0 || j >= 16 * each) {
                        return still[j < 0 ? 0 : 16];
                    }
                    const auto from = static_cast<std::size_t>(j / each);
                    const auto left = each - 1 - j % each;
                    return left == 0 ? still[from + 1]
                                                                    : between(designs[from], designs[from + 1],
                                                                              static_cast<double>(left) / static_cast<double>(each));
                };
                for (int i = 1; i <= 60; ++i) {
                    // A third and two thirds of the way over each ramp, and its end, and a quarter as long again.
                    const auto n = static_cast<std::size_t>(static_cast<double>(each) * i / 3.0);
                    const most v = most_of(weights(static_cast<std::size_t>(count), n, frames, words));
                    if (v.port > top.port) {
                        at_frame = static_cast<double>(n);
                    }
                    top.see(v);
                }
                return std::pair<most, double>{top, at_frame};
            };
            std::array<std::pair<double, move>, 3> best{};
            most                                   all;
            const auto                             tried_port = [&](const move& m) {
                const most v = play(m).first;
                all.see(v);
                return v.port;
            };
            for (int i = 0; i < tries; ++i) {
                move m{};
                for (std::size_t j = 0; j < 4; ++j) {
                    double u = unit(draw);
                    u        = unit(draw) < 0.5 ? (u < 0.5 ? 0.1 * u : 1.0 - 0.1 * (1.0 - u)) : u;
                    m.x[j]   = low[j] + (high[j % 2] - low[j]) * u;
                }
                const double v = tried_port(m);
                if (v > best[2].first) {
                    best[2] = {v, m};
                    std::sort(best.begin(), best.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
                }
            }
            std::printf("%d section%s:", count, count == 1 ? " " : "s");
            std::pair<double, move> top{};
            for (auto& [v, m] : best) {
                double reach = 0.15;
                for (int i = 0; i < tries / 3; ++i) {
                    move next = m;
                    for (std::size_t j = 0; j < 4; ++j) {
                        if (unit(draw) < 0.6) {
                            next.x[j] += (high[j % 2] - low[j]) * reach * (2.0 * unit(draw) - 1.0);
                            next.x[j] = std::min(high[j % 2], std::max(low[j], next.x[j]));
                        }
                    }
                    const double to = tried_port(next);
                    if (to > v) {
                        v = to;
                        m = next;
                    }
                    else {
                        reach = std::max(0.002, reach * 0.9);
                    }
                }
                std::printf(" %.4g", v);
                if (v > top.first) {
                    top = {v, m};
                }
            }
            std::printf(
                "; %.4g from %.4g at Q %.3g to %.4g at Q %.3g, %.0f frames on; the largest state met %.4g, the largest joint "
                "%.4g\n",
                top.first, std::exp(top.second.x[0]), std::exp(top.second.x[1]), std::exp(top.second.x[2]),
                std::exp(top.second.x[3]), play(top.second).second, all.state, all.joint);
            std::fflush(stdout);
        }
    }

    // --- The transposed filter against the filter -------------------------------------------------------

    /// Each node's sum again, an impulse at a time put through the filter itself.
    void forward() {
        std::mt19937_64                        draw(9);
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        double                                 off = 0.0;
        for (int i = 0; i < 60; ++i) {
            const int  count = 1 + i % 4;
            const auto any   = [&] {
                return sketch::design<double>(0.03 + 0.42 * unit(draw), 0.35 + 3.0 * unit(draw), band_fit::centre,
                                                count, split::even);
            };
            const list        a = any(), b = any();
            const auto        length = static_cast<std::ptrdiff_t>(i % 3 == 0 ? 0 : 40 * (i % 3));
            const std::size_t n      = 1 + static_cast<std::size_t>(90.0 * unit(draw));
            const auto        words  = [&](std::ptrdiff_t j) {
                return j < 0 ? runs_of(a)
                                     : (j + 1 < length
                                            ? between(a, b, static_cast<double>(length - 1 - j) / static_cast<double>(length))
                                            : runs_of(b));
            };
            const auto                  back = weights(a.size(), n, 200.0, words);
            std::array<double, k_nodes> sum{};
            for (std::ptrdiff_t from = -1500; from < static_cast<std::ptrdiff_t>(n); ++from) {
                std::array<std::array<double, 2>, 4> ic{};
                std::array<double, 4>                handed{};
                for (std::ptrdiff_t j = from; j < static_cast<std::ptrdiff_t>(n); ++j) {
                    const words_of_all w = words(j);
                    double             v = j == from ? 1.0 : 0.0;
                    for (std::size_t s = 0; s < a.size(); ++s) {
                        const double v1 = w[s].a1 * ic[s][0] + w[s].a2 * (v - ic[s][1]);
                        ic[s][0]        = 2.0 * v1 - ic[s][0];
                        ic[s][1]        = ic[s][1] + 2.0 * w[s].g * v1;
                        v               = w[s].m * v1;
                        handed[s]       = v;
                    }
                }
                for (std::size_t s = 0; s < a.size(); ++s) {
                    sum[2 * s] += std::fabs(ic[s][0]);
                    sum[2 * s + 1] += std::fabs(ic[s][1]);
                    sum[s + 1 == a.size() ? 11 : 8 + s] += std::fabs(handed[s]);
                }
            }
            for (std::size_t k = 0; k < k_nodes; ++k) {
                off = sum[k] > 0.0 ? std::max(off, std::fabs(back[k] / sum[k] - 1.0)) : off;
            }
        }
        std::printf(
            "60 moves, steps and ramps of 40 and 80 frames: every node's sum by the transposed filter is within %.1e of an impulse a "
            "frame through the filter itself\n",
            off);

        // And the difference equation's, in its own numbers: a step, the last output of each count of sections.
        double other = 0.0;
        for (int i = 0; i < 40; ++i) {
            const int  count = 1 + i % 4;
            const auto any   = [&] {
                return sketch::design<double>(0.03 + 0.42 * unit(draw), 0.35 + 3.0 * unit(draw), band_fit::centre,
                                                count, split::even);
            };
            const list        a = any(), b = any();
            const std::size_t n   = 1 + static_cast<std::size_t>(90.0 * unit(draw));
            double            sum = 0.0;
            for (std::ptrdiff_t from = -1500; from < static_cast<std::ptrdiff_t>(n); ++from) {
                std::array<std::array<double, 2>, 5> y{};
                for (std::ptrdiff_t j = from; j < static_cast<std::ptrdiff_t>(n); ++j) {
                    double v = j == from ? 1.0 : 0.0, two_ago = y[0][1];
                    y[0] = {v, y[0][0]};
                    for (std::size_t s = 0; s < a.size(); ++s) {
                        const section<double>& r  = (j < 0 ? a : b)[s];
                        const double           a1 = 1.0 / (1.0 + r.g * (r.g + r.k));
                        v                         = a1
                            * (r.m1 * r.g * (v - two_ago) + 2.0 * (1.0 - r.g * r.g) * y[s + 1][0]
                               - (1.0 - r.g * r.k + r.g * r.g) * y[s + 1][1]);
                        two_ago  = y[s + 1][1];
                        y[s + 1] = {v, y[s + 1][0]};
                    }
                    if (j + 1 == static_cast<std::ptrdiff_t>(n)) {
                        sum += std::fabs(v);
                    }
                }
            }
            other = std::max(other, std::fabs(direct_most(a, b, n).port / sum - 1.0));
        }
        std::printf(
            "40 steps of the difference equation: the band's sum by its recursion back is within %.1e of the same\n",
            other);
    }

} // namespace

int main(int argc, char** argv) {
    const auto fit_of = [](const char* name) {
        return std::strcmp(name, "centre") == 0 ? band_fit::centre : band_fit::edges;
    };
    if (argc == 2 && std::strcmp(argv[1], "rest") == 0) {
        rest();
    }
    else if (argc == 2 && std::strcmp(argv[1], "corners") == 0) {
        corners();
    }
    else if (argc == 10 && std::strcmp(argv[1], "moves") == 0) {
        moves({fit_of(argv[2]), static_cast<std::size_t>(std::atol(argv[3])),
               static_cast<std::size_t>(std::atol(argv[4])), std::atof(argv[5]), std::atof(argv[6]),
               std::atof(argv[7])},
              static_cast<unsigned>(std::atol(argv[8])), std::atoi(argv[9]));
    }
    else if (argc == 8 && std::strcmp(argv[1], "direct") == 0) {
        moves({fit_of(argv[2]), 0, 0, std::atof(argv[3]), std::atof(argv[4]), std::atof(argv[5]), true},
              static_cast<unsigned>(std::atol(argv[6])), std::atoi(argv[7]));
    }
    else if (argc == 7 && std::strcmp(argv[1], "rule") == 0) {
        rule(fit_of(argv[2]), std::atof(argv[3]), std::atof(argv[4]), static_cast<unsigned>(std::atol(argv[5])),
             std::atoi(argv[6]));
    }
    else if (argc == 2 && std::strcmp(argv[1], "forward") == 0) {
        forward();
    }
    else {
        return 2;
    }
    return 0;
}
