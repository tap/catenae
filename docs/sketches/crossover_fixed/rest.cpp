// Copyright 2026 Timothy Place

/// @file rest.cpp
/// @brief `rest ORDER`: the most every kind of node of a crossover at rest reaches under any input of peak 1,
/// at 2 to 16 bands, over layouts from the lowest corner to the highest and then climbing from the worst of
/// them.
///
/// Throwaway (docs/sketches/crossover_fixed). The most is the sum of the magnitudes of the impulse response
/// from the input to that node, over the words the fixed kernel runs, in double, followed until the memory is
/// 1e-7 of its largest: the input that reaches it is that response's signs reversed. A layout met is no
/// bound over others.

#include <cstring>
#include <random>
#include <string>

#include "walk.h"

namespace {

    using namespace sketch;

    enum { k_state, k_inner, k_joint, k_band, k_sum, k_kinds };
    constexpr const char* k_names[k_kinds] = {"state", "inner", "joint", "band", "sum"};

    using figures = std::array<double, k_kinds>;

    /// `inner` is v3, the input less the second state, the largest a frame forms beside its states.
    figures reach(const walk& t, const std::vector<double>& cycles) {
        const std::vector<four<double>> words = as_numbers<double>(fixed_words(g_words(cycles), t.order));
        std::vector<double>             ic(2 * t.sections), v(t.values), y(t.bands), total(5 * t.ops.size() + t.bands);
        std::vector<double>             before(2 * t.sections);
        double                          whole = 0.0, largest = 0.0;
        const std::size_t               ops = t.ops.size();
        for (std::size_t n = 0; n < 3000000; ++n) {
            before = ic;
            frame(t, words, ic, n == 0 ? 1.0 : 0.0, v, y.data(), [&](std::size_t o, double, double a, double b) {
                total[3 * ops + o] += std::fabs(a);
                total[4 * ops + o] += std::fabs(b);
            });
            double now = 0.0;
            for (std::size_t o = 0; o < ops; ++o) {
                const double p = std::fabs(ic[2 * t.ops[o].at]), q = std::fabs(ic[2 * t.ops[o].at + 1]);
                total[o] += p;
                total[ops + o] += q;
                total[2 * ops + o] += std::fabs(v[t.ops[o].from] - before[2 * t.ops[o].at + 1]);
                now = std::max({now, p, q});
            }
            double sum = 0.0;
            for (std::size_t b = 0; b < t.bands; ++b) {
                total[5 * ops + b] += std::fabs(y[b]);
                sum += y[b];
            }
            whole += std::fabs(sum);
            largest = std::max(largest, now);
            if (now < 1.0e-7 * largest) {
                break;
            }
        }
        figures out{};
        for (std::size_t o = 0; o < ops; ++o) {
            out[k_state] = std::max({out[k_state], total[o], total[ops + o]});
            out[k_inner] = std::max(out[k_inner], total[2 * ops + o]);
            out[k_joint] = std::max({out[k_joint], total[3 * ops + o], total[4 * ops + o]});
        }
        for (std::size_t b = 0; b < t.bands; ++b) {
            out[k_band] = std::max(out[k_band], total[5 * ops + b]);
        }
        out[k_sum] = whole;
        return out;
    }

    bool allowed(const std::vector<double>& f) {
        const std::vector<word> g = g_words(f);
        for (std::size_t s = 0; s < g.size(); ++s) {
            if (f[s] < 1.0e-4 || static_cast<float>(f[s]) > 0.49F || (s > 0 && g[s] <= g[s - 1])) {
                return false;
            }
        }
        return true;
    }

    std::string text(const std::vector<double>& f) {
        std::string out;
        char        one[32];
        for (const double x : f) {
            std::snprintf(one, sizeof one, " %.7g", x);
            out += one;
        }
        return out;
    }

    struct best {
        figures                          most{};
        std::vector<std::vector<double>> at{k_kinds};

        void take(const figures& now, const std::vector<double>& f) {
            for (std::size_t k = 0; k < k_kinds; ++k) {
                if (now[k] > most[k]) {
                    most[k] = now[k];
                    at[k]   = f;
                }
            }
        }
    };

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        return 2;
    }
    const std::size_t order  = std::stoul(argv[1]);
    const std::size_t climbs = argc > 2 ? std::stoul(argv[2]) : 120;
    std::printf("LR%zu at rest, the most under any input of peak 1.0: over spreads between ten corners, corners "
                "crowded at each, then %zu steps of a climb for each kind\n",
                order, climbs);
    std::printf("bands sections");
    for (const char* name : k_names) {
        std::printf("  %8s climbed", name);
    }
    std::printf("\n");
    const std::vector<double> points = {1.0e-4, 5.0e-4, 0.002, 0.01, 0.05, 0.1, 0.25, 0.4, 0.47, 0.49};
    std::mt19937              draw(static_cast<std::uint32_t>(order));
    std::vector<std::string>  where;
    for (std::size_t bands = 2; bands <= 16; ++bands) {
        const walk t(bands, order);
        best       all;
        const auto look = [&](const std::vector<double>& f) {
            if (allowed(f)) {
                all.take(reach(t, f), f);
            }
        };
        for (std::size_t i = 0; i < points.size(); ++i) {
            for (std::size_t j = i + 1; bands > 2 && j < points.size(); ++j) {
                look(spread(bands, points[i], points[j]));
            }
            if (bands == 2) {
                look({points[i]});
                continue;
            }
            for (const double gap : {1.0e-6, 1.0e-4, 1.0e-3, 0.01, 0.1, 0.25}) {
                // Up from the corner by parts of it where it is low, down from it by parts of the rate where high.
                std::vector<double> f;
                for (std::size_t s = 0; s + 1 < bands; ++s) {
                    const auto n = static_cast<double>(s);
                    f.push_back(points[i] < 0.3 ? points[i] * std::pow(1.0 + std::max(gap, 6.0e-5), n)
                                                : points[i] - gap * 0.1 * static_cast<double>(bands - 2 - s));
                }
                look(f);
            }
        }
        const figures grid = all.most;
        for (std::size_t k = 0; bands > 2 && k < k_kinds; ++k) {
            std::vector<double>              f    = all.at[k];
            double                           size = 0.3;
            std::normal_distribution<double> step(0.0, 1.0);
            for (std::size_t c = 0; c < climbs; ++c) {
                // In the logarithm of f / (0.4901 - f), which spreads out both ends of the range.
                std::vector<double> to    = f;
                const std::size_t   first = draw() % to.size();
                const std::size_t   last  = draw() % 3 == 0 ? to.size() : first + 1;
                const double        by    = size * step(draw);
                for (std::size_t s = first; s < last; ++s) {
                    const double x = std::log(to[s] / (0.4901 - to[s])) + by;
                    to[s]          = std::clamp(0.4901 / (1.0 + std::exp(-x)), 1.0e-4, 0.49);
                }
                std::sort(to.begin(), to.end());
                if (!allowed(to)) {
                    size = std::max(size * 0.97, 1.0e-4);
                    continue;
                }
                const double  was = all.most[k];
                const figures now = reach(t, to);
                all.take(now, to);
                if (now[k] > was) {
                    f    = to;
                    size = std::min(size * 1.5, 1.0);
                }
                else {
                    size = std::max(size * 0.95, 1.0e-4);
                }
            }
        }
        std::printf("%5zu %8zu", bands, t.sections);
        for (std::size_t k = 0; k < k_kinds; ++k) {
            std::printf("  %8.2f %7.2f", grid[k], all.most[k]);
        }
        std::printf("\n");
        std::fflush(stdout);
        if (bands == 2 || bands == 4 || bands == 10 || bands == 16) {
            for (std::size_t k = 0; k < k_kinds; ++k) {
                where.push_back(std::to_string(bands) + " bands, " + k_names[k] + ":" + text(all.at[k]));
            }
        }
    }
    std::printf("the corners of each largest, cycles per sample\n");
    for (const std::string& line : where) {
        std::printf("  %s\n", line.c_str());
    }
    return 0;
}
