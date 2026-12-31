// Copyright 2026 Timothy Place

/// @file room.cpp
/// @brief The input's peak at which a crossover in Q4.27 loses nothing, at rest and as its design moves: a longer
/// search than rest.cpp's for the largest of each kind of node, and the worst of each played through the integers.
///
///   room rest ORDER MOST BANDS...            the largest of each kind at rest, each climb to MOST steps at the most
///   room at ORDER 0 WORDS...                 the largest band and the sum of one design at rest, each `g` in Q5.26
///   room moves ORDER RAMP BANDS... @FILE...  the moves that climb.cpp ended on in each FILE, over RAMP frames, 0 a
///   step
///
/// Throwaway (docs/sketches/crossover_fixed). As in rest.cpp a figure is the sum of the magnitudes of the weights
/// every input has in a node, in units of an input of peak 1.0, over the words the kernel runs; so the input's peak
/// that keeps the node within a limit is the limit over the figure. The limits are 16.0 for a band and for the bands'
/// sum, 1,024 for what a section hands on and 2,880 for a state. At rest the search runs 16 designs side by side in
/// `float`, over climb.cpp's lists and corners by fractions of an octave, then four climbs a kind, made twice as long
/// until a doubling gains less than 0.2 %, twice running. The sum's climbs run the product of the crossovers'
/// all-passes in place of the tree, whose bands sum to it, and a state's, far from its limit, end at 128 steps. What is
/// printed is worked again in `double` over the tree, to 1e-8 of the memory's largest. Over the designs it is the
/// largest met and no bound.
///
/// `play` is the integers' own frame (walk.h, held to kernel.h by kernel.cpp) on the input whose signs are the
/// weights', the ramp's `a1` by the quotient: at a peak a thousandth under the one that holds, a thousandth over it,
/// and at 1.0.
///
/// A node's number is the order in which `tests/crossover_fixed_support.h` takes them.

#define main climb_main
#include "climb.cpp"
#undef main

namespace room {

    using namespace sketch;

    enum { k_state, k_joint, k_band, k_sum, k_kinds };
    constexpr const char* k_names[k_kinds]  = {"state", "joint", "band", "sum"};
    constexpr double      k_limits[k_kinds] = {2880.0, 1024.0, 16.0, 16.0};
    constexpr std::size_t k_wide            = 16;

    using corners = std::vector<float>;
    using lanes   = std::array<float, k_wide>;
    using most    = std::array<std::array<double, k_wide>, k_kinds>;

    /// The words of up to 16 designs, a lane each, a short batch's last design again in the lanes left.
    struct wide_words {
        lanes g, k, a1, a2;
    };

    std::vector<wide_words> side_by_side(const std::vector<corners>& designs, std::size_t order) {
        std::vector<wide_words> out;
        for (std::size_t j = 0; j < k_wide; ++j) {
            const auto w = as_numbers<float>(fixed_words(words_of(designs[std::min(j, designs.size() - 1)]), order));
            out.resize(w.size());
            for (std::size_t i = 0; i < w.size(); ++i) {
                out[i].g[j]  = w[i].g;
                out[i].k[j]  = w[i].k;
                out[i].a1[j] = w[i].a1;
                out[i].a2[j] = w[i].a2;
            }
        }
        return out;
    }

    /// One section's frame in every lane, its totals added to; `Low` and `High` as in climb.cpp.
    template <bool Low, bool High>
    void section(const wide_words& w, const lanes& v0, lanes* ic, lanes* low, lanes* high, lanes* total) {
        for (std::size_t j = 0; j < k_wide; ++j) {
            const float a = ic[0][j], b = ic[1][j], x = v0[j];
            const float v1 = w.a1[j] * a + w.a2[j] * (x - b);
            const float v2 = b + w.g[j] * v1;
            ic[0][j]       = 2.0F * v1 - a;
            ic[1][j]       = 2.0F * v2 - b;
            total[0][j] += std::fabs(ic[0][j]);
            total[1][j] += std::fabs(ic[1][j]);
            if constexpr (Low) {
                (*low)[j] = v2;
                total[2][j] += std::fabs(v2);
            }
            if constexpr (High) {
                (*high)[j] = x - w.k[j] * v1 - v2;
                total[3][j] += std::fabs((*high)[j]);
            }
            if constexpr (!Low && !High) {
                (*high)[j] = x - 2.0F * w.k[j] * v1;
                total[3][j] += std::fabs((*high)[j]);
            }
        }
    }

    /// Whether every lane's memory is under 1e-6 of the impulse.
    bool quiet(const std::vector<lanes>& ic) {
        float now = 0.0F;
        for (const lanes& each : ic) {
            for (const float x : each) {
                now = std::max(now, std::fabs(x));
            }
        }
        return now < 1.0e-6F;
    }

    lanes impulse(std::size_t n) {
        lanes out{};
        if (n == 0) {
            out.fill(1.0F);
        }
        return out;
    }

    /// The figures of up to 16 designs over the whole tree.
    most of_trees(const walk& t, const std::vector<corners>& designs) {
        const std::vector<wide_words> words = side_by_side(designs, t.order);
        std::vector<lanes>            ic(2 * t.sections), v(t.values), total(4 * t.ops.size()), out(t.bands + 1);
        for (std::size_t n = 0; n < 200000 && (n % 256 != 0 || n == 0 || !quiet(ic)); ++n) {
            v[0] = impulse(n);
            for (std::size_t o = 0; o < t.ops.size(); ++o) {
                const op&         p  = t.ops[o];
                const wide_words& w  = words[p.split * t.pairs + p.pair];
                lanes*            at = &ic[2 * p.at];
                switch (p.kind) {
                case part::split:
                    section<true, true>(w, v[p.from], at, &v[p.to], &v[p.to_high], &total[4 * o]);
                    break;
                case part::low:
                    section<true, false>(w, v[p.from], at, &v[p.to], nullptr, &total[4 * o]);
                    break;
                case part::high:
                    section<false, true>(w, v[p.from], at, nullptr, &v[p.to], &total[4 * o]);
                    break;
                case part::pass:
                    section<false, false>(w, v[p.from], at, nullptr, &v[p.to], &total[4 * o]);
                    break;
                }
            }
            lanes sum{};
            for (std::size_t b = 0; b < t.bands; ++b) {
                for (std::size_t j = 0; j < k_wide; ++j) {
                    out[b][j] += std::fabs(v[t.outs[b]][j]);
                    sum[j] += v[t.outs[b]][j];
                }
            }
            for (std::size_t j = 0; j < k_wide; ++j) {
                out[t.bands][j] += std::fabs(sum[j]);
            }
        }
        most best{};
        for (std::size_t j = 0; j < k_wide; ++j) {
            for (std::size_t i = 0; i < total.size(); ++i) {
                const std::size_t kind = i % 4 < 2 ? k_state : k_joint;
                best[kind][j]          = std::max(best[kind][j], static_cast<double>(total[i][j]));
            }
            for (std::size_t b = 0; b < t.bands; ++b) {
                best[k_band][j] = std::max(best[k_band][j], static_cast<double>(out[b][j]));
            }
            best[k_sum][j] = static_cast<double>(out[t.bands][j]);
        }
        return best;
    }

    /// The sum's figure alone, of the all-passes in a row.
    most of_sums(const walk& t, const std::vector<corners>& designs) {
        const std::vector<wide_words> words = side_by_side(designs, t.order);
        std::vector<lanes>            ic(2 * words.size());
        std::array<lanes, 4>          total{};
        lanes                         sum{};
        for (std::size_t n = 0; n < 200000 && (n % 256 != 0 || n == 0 || !quiet(ic)); ++n) {
            lanes x = impulse(n);
            for (std::size_t i = 0; i < words.size(); ++i) {
                section<false, false>(words[i], x, &ic[2 * i], nullptr, &x, total.data());
            }
            for (std::size_t j = 0; j < k_wide; ++j) {
                sum[j] += std::fabs(x[j]);
            }
        }
        most best{};
        for (std::size_t j = 0; j < k_wide; ++j) {
            best[k_sum][j] = static_cast<double>(sum[j]);
        }
        return best;
    }

    // --- The search at rest ----------------------------------------------------------------------

    struct family {
        const char*          name;
        std::vector<corners> designs;
    };

    /// Corners `by` of an octave apart, up from `low`, or down from `high` where `low` is 0.
    corners fractions(std::size_t count, double low, double high, double by) {
        corners f(count);
        for (std::size_t i = 0; i < count; ++i) {
            f[i] = static_cast<float>(low > 0.0 ? low * std::exp2(by * static_cast<double>(i))
                                                : high * std::exp2(-by * static_cast<double>(count - 1 - i)));
        }
        ordered(f, k_top);
        return f;
    }

    std::vector<family> families(std::size_t count) {
        std::vector<family> out = {{"top", {}},    {"bottom", {}}, {"parted", {}}, {"spread", {}},
                                   {"thirds", {}}, {"other", {}},  {"usual", {}}};
        for (const float at : {k_top, 0.4535F, 0.4167F}) {
            out[0].designs.push_back(crowded(count, at));
        }
        out[1].designs.push_back(parted(count, count, k_top, k_top));
        for (std::vector<corners> more : {crowds(count, k_top), middles(count, k_top)}) {
            out[2].designs.insert(out[2].designs.end(), more.begin(), more.end());
        }
        // Two crowds, one at the lowest and one higher, wherever they part.
        for (const float at : {0.02F, 0.1F, 0.25F, 0.34F, 0.38F, 0.41F, 0.42F, 0.43F, 0.45F, 0.47F, 0.485F, k_top}) {
            for (std::size_t low = 1; low < count; ++low) {
                out[2].designs.push_back(parted(count, low, at, k_top));
            }
        }
        out[3].designs = spreads(count, k_top);
        for (const double low : {1.0e-4, 2.0e-4, 5.0e-4, 0.002, 0.01, 0.03, 0.0}) {
            out[4].designs.push_back(fractions(count, low, 0.49, 1.0 / 3.0));
        }
        for (const double by : {1.0, 0.75, 0.5, 1.0 / 6.0, 1.0 / 12.0}) {
            for (const double low : {1.0e-4, 5.0e-4, 0.002, 0.01, 0.0}) {
                out[5].designs.push_back(fractions(count, low, 0.49, by));
            }
        }
        // As the default design's: bands spaced evenly in the logarithm from 100 Hz to 10 kHz at 48 kHz.
        const std::vector<double> f = spread(count + 2, 100.0 / 48000.0, 10000.0 / 48000.0);
        corners                   usual;
        for (std::size_t i = 0; i < count; ++i) {
            usual.push_back(static_cast<float>(std::sqrt(f[i] * f[i + 1])));
        }
        out[6].designs.push_back(count == 1 ? corners{1000.0F / 48000.0F} : usual);
        return out;
    }

    struct found {
        double  figure = 0.0;
        corners at;
    };

    struct mover {
        found     best;
        double    size = 0.4;
        generator draw;
    };

    /// Four climbs side by side, four tries of each a batch, to `most_steps` tries of each at the most.
    found climbed(const walk& t, std::size_t kind, const std::array<found, 4>& from, std::size_t most_steps,
                  std::string& said) {
        std::array<mover, 4> climbs;
        double               top = 0.0;
        for (std::size_t c = 0; c < climbs.size(); ++c) {
            climbs[c].best = from[c];
            climbs[c].draw.seed(static_cast<std::uint32_t>(1000 * t.bands + 10 * kind + c));
            top = std::max(top, from[c].figure);
        }
        std::size_t done = 0, still = 0;
        for (std::size_t to = 128; to <= most_steps && still < 2; to *= 2) {
            const double was = top;
            for (; done < to; done += k_wide / climbs.size()) {
                std::vector<corners> tries;
                for (std::size_t j = 0; j < k_wide; ++j) {
                    mover&  c = climbs[j % climbs.size()];
                    corners f = c.best.at;
                    stir(f, k_top, c.size, c.draw);
                    tries.push_back(f);
                }
                const most now = kind == k_sum ? of_sums(t, tries) : of_trees(t, tries);
                for (std::size_t c = 0; c < climbs.size(); ++c) {
                    bool gained = false;
                    for (std::size_t j = c; j < k_wide; j += climbs.size()) {
                        if (now[kind][j] > climbs[c].best.figure) {
                            climbs[c].best = {now[kind][j], tries[j]};
                            gained         = true;
                        }
                    }
                    double& size = climbs[c].size;
                    size         = gained ? std::min(1.0, size * 1.5) : (size < 1.0e-3 ? 0.4 : size * 0.9);
                    top          = std::max(top, climbs[c].best.figure);
                }
            }
            still = top < was * 1.002 ? still + 1 : 0;
        }
        char line[160];
        std::snprintf(line, sizeof line, "%zu bands %s: from %.2f, %zu steps, each climb %.2f %.2f %.2f %.2f", t.bands,
                      k_names[kind], std::max({from[0].figure, from[1].figure, from[2].figure}), done,
                      climbs[0].best.figure, climbs[1].best.figure, climbs[2].best.figure, climbs[3].best.figure);
        said = line;
        return std::max_element(climbs.begin(), climbs.end(),
                                [](const mover& x, const mover& y) { return x.best.figure < y.best.figure; })
            ->best;
    }

    // --- The figures again in double, and the integers -------------------------------------------

    /// One value of a frame: a section's memory, what it hands on, a band or the sum.
    struct target {
        std::size_t kind = k_band, index = 0;
        double      figure = 0.0;
    };

    /// The values of one frame, in the order: every state, every node by the tests' numbers, the bands, the sum.
    struct layout_of_nodes {
        const walk&              t;
        std::vector<std::size_t> low; ///< each op's first node

        explicit layout_of_nodes(const walk& t_)
        : t(t_) {
            for (const op& p : t.ops) {
                std::size_t before = 0;
                for (const op& q : t.ops) {
                    before += q.kind == part::split && q.at < p.at ? 1U : 0U;
                }
                low.push_back(p.at + before);
            }
        }

        std::size_t states() const {
            return 2 * t.sections;
        }
        std::size_t nodes() const {
            return t.sections + t.bands - 1;
        }
        std::size_t count() const {
            return states() + nodes() + t.bands + 1;
        }
        target of(std::size_t i) const {
            if (i < states()) {
                return {k_state, i};
            }
            i -= states();
            if (i < nodes()) {
                return {k_joint, i};
            }
            i -= nodes();
            return i < t.bands ? target{k_band, i} : target{k_sum, 0};
        }
        std::size_t place(const target& what) const {
            const std::size_t from[] = {0, states(), states() + nodes(), states() + nodes() + t.bands};
            return from[what.kind] + what.index;
        }
        std::string text(const target& what) const {
            char out[64];
            if (what.kind == k_state) {
                std::snprintf(out, sizeof out, "section %zu ic%zu", what.index / 2, what.index % 2 + 1);
            }
            else if (what.kind == k_joint) {
                std::snprintf(out, sizeof out, "node %zu", what.index);
            }
            else if (what.kind == k_band) {
                std::snprintf(out, sizeof out, "band %zu", what.index);
            }
            else {
                std::snprintf(out, sizeof out, "the sum");
            }
            return out;
        }
    };

    /// One column's frame in `double`, all its values into `now`.
    void values(const layout_of_nodes& n, const std::vector<four<double>>& words, std::vector<double>& ic, double x,
                std::vector<double>& v, std::vector<double>& now) {
        const std::size_t nodes = n.states(), bands = nodes + n.nodes();
        frame(n.t, words, ic, x, v, &now[bands], [&](std::size_t o, double, double first, double second) {
            now[nodes + n.low[o]] = first;
            if (n.t.ops[o].kind == part::split) {
                now[nodes + n.low[o] + 1] = second;
            }
        });
        std::copy(ic.begin(), ic.end(), now.begin());
        now.back() = std::accumulate(now.begin() + static_cast<std::ptrdiff_t>(bands), now.end() - 1, 0.0);
    }

    /// The largest of each kind at rest, and the weights of each by the input's age.
    struct at_rest {
        std::array<target, k_kinds>              worst;
        std::array<std::vector<double>, k_kinds> weights;
    };

    at_rest again(const layout_of_nodes& n, const std::vector<word>& g) {
        const std::vector<four<double>> words = as_numbers<double>(fixed_words(g, n.t.order));
        at_rest                         out;
        std::vector<double>             total(n.count());
        for (int pass = 0; pass < 2; ++pass) {
            std::vector<double> ic(n.states()), v(n.t.values), now(n.count());
            double              largest = 0.0;
            for (std::size_t f = 0; f < 400000; ++f) {
                values(n, words, ic, f == 0 ? 1.0 : 0.0, v, now);
                double left = 0.0;
                for (const double x : ic) {
                    left = std::max(left, std::fabs(x));
                }
                largest = std::max(largest, left);
                for (std::size_t i = 0; pass == 0 && i < total.size(); ++i) {
                    total[i] += std::fabs(now[i]);
                }
                for (std::size_t k = 0; pass == 1 && k < k_kinds; ++k) {
                    out.weights[k].push_back(now[n.place(out.worst[k])]);
                }
                if (left < 1.0e-8 * largest) {
                    break;
                }
            }
            for (std::size_t i = 0; pass == 0 && i < total.size(); ++i) {
                target what = n.of(i);
                what.figure = total[i];
                if (what.figure > out.worst[what.kind].figure) {
                    out.worst[what.kind] = what;
                }
            }
        }
        return out;
    }

    /// What a run of the integers came to, in units of 1.0, and how many values its limits and the ports held.
    struct played {
        double      reached = 0.0; ///< the largest of the kind looked at, before a port holds it
        std::size_t states = 0, joints = 0, bands = 0, sums = 0;
    };

    /// `signs` at a peak, the oldest first, through the integers: `held` frames at rest at `from`, then `to` over
    /// `ramp` frames, and `after` frames of silence.
    played play(const walk& t, const std::vector<word>& from, const std::vector<word>& to, std::uint32_t ramp,
                std::size_t held, const std::vector<signed char>& signs, double peak, std::size_t kind,
                std::size_t after) {
        const value                   unit  = value{1} << 51;
        const value                   state = d::k_svf_state_limit<value>;
        const auto                    x     = static_cast<value>(std::nearbyint(peak * 134217728.0)) << k_below;
        const std::vector<four<word>> goal  = fixed_words(to, t.order);
        std::vector<four<word>>       words = fixed_words(from, t.order);
        std::vector<value>            ic(2 * t.sections), v(t.values), y(t.bands), step;
        played                        out;
        const std::size_t             moving = ramp > 1 ? ramp - 1 : 0;
        const auto                    met    = [&](std::size_t k, value z) {
            if (k == kind) {
                out.reached = std::max(out.reached, std::fabs(static_cast<double>(z)) / static_cast<double>(unit));
            }
        };
        for (std::size_t s = 0; s < to.size(); ++s) {
            step.push_back(moving == 0 ? 0 : d::svf_ramp_step(from[s], to[s], ramp));
        }
        for (std::size_t f = 0; f < signs.size() + after; ++f) {
            if (f >= held && f < held + moving) {
                std::vector<word> g;
                for (std::size_t s = 0; s < to.size(); ++s) {
                    const auto left = static_cast<value>(held + moving - f);
                    g.push_back(static_cast<word>(to[s] - catenae::shift_right(step[s] * left, 30)));
                }
                words = fixed_words(g, t.order);
            }
            else if (f == held + moving) {
                words = goal;
            }
            frame(t, words, ic, f < signs.size() ? x * signs[f] : 0, v, y.data(),
                  [&](std::size_t, value, value first, value second) {
                      met(k_joint, first);
                      met(k_joint, second);
                      out.joints += (first >= sketch::k_joint || first <= -sketch::k_joint ? 1U : 0U)
                                    + (second >= sketch::k_joint || second <= -sketch::k_joint ? 1U : 0U);
                  });
            for (const value z : ic) {
                met(k_state, z);
                out.states += z == state || z == -state ? 1U : 0U;
            }
            value sum = 0;
            for (const value z : y) {
                met(k_band, z);
                const value whole = catenae::shift_right(z + (value{1} << (k_below - 1)), k_below);
                out.bands += whole > std::numeric_limits<sample>::max() || whole < std::numeric_limits<sample>::min();
                sum += as_sample(z);
            }
            met(k_sum, sum * (value{1} << k_below));
            out.sums += sum > std::numeric_limits<sample>::max() || sum < std::numeric_limits<sample>::min();
        }
        return out;
    }

    void say(const char* at, double peak, const played& p, std::size_t kind) {
        std::printf(
            "    played at %s %.5f: %s to %.3f of 1.0, %.4f of the peak; held: states %zu, joints %zu, bands %zu, "
            "sums %zu\n",
            at, peak, k_names[kind], p.reached, p.reached / peak, p.states, p.joints, p.bands, p.sums);
    }

    /// The input that is worst for a figure, at the peak that holds and about it.
    void about(const walk& t, const std::vector<word>& from, const std::vector<word>& to, std::uint32_t ramp,
               std::size_t held, const std::vector<signed char>& signs, const target& what, std::size_t after) {
        const double holds = k_limits[what.kind] / what.figure;
        if (holds < 16.0) {
            say("0.999 of it,", 0.999 * holds, play(t, from, to, ramp, held, signs, 0.999 * holds, what.kind, after),
                what.kind);
            say("1.001 of it,", std::min(1.001 * holds, 15.999),
                play(t, from, to, ramp, held, signs, std::min(1.001 * holds, 15.999), what.kind, after), what.kind);
        }
        say("a peak of", 1.0, play(t, from, to, ramp, held, signs, 1.0, what.kind, after), what.kind);
    }

    std::string list(const std::vector<word>& g) {
        std::string out;
        for (const word one : g) {
            out += (out.empty() ? "" : ", ") + std::to_string(one);
        }
        return out;
    }

    std::vector<signed char> signs_of(const std::vector<double>& weights) {
        std::vector<signed char> out;
        for (const double w : weights) {
            out.push_back(w < 0.0 ? -1 : 1);
        }
        return out;
    }

    struct witness {
        std::size_t       bands, kind;
        std::vector<word> g;
    };

    /// The largest value of a kind of one design, and its worst input played.
    void shown(std::size_t order, const witness& w) {
        const walk            t(w.bands, order);
        const layout_of_nodes n(t);
        const at_rest         full    = again(n, w.g);
        const target&         what    = full.worst[w.kind];
        std::vector<double>   weights = full.weights[w.kind];
        double                sum     = 0.0;
        std::size_t           enough  = 0;
        while (sum < 0.999 * what.figure) {
            sum += std::fabs(weights[enough++]);
        }
        std::printf("  %zu bands, %s %.3f, %s, holds to %.4f; %zu frames, the last %zu of them all but a "
                    "thousandth\n    {%s}\n",
                    w.bands, k_names[w.kind], what.figure, n.text(what).c_str(), k_limits[w.kind] / what.figure,
                    weights.size(), enough, list(w.g).c_str());
        std::reverse(weights.begin(), weights.end());
        about(t, w.g, w.g, 0, 0, signs_of(weights), what, 0);
        std::fflush(stdout);
    }

    int rest(std::size_t order, std::size_t most_steps, const std::vector<std::size_t>& counts) {
        std::printf(
            "LR%zu at rest: the largest of each kind met, for an input of peak 1.0, and the input's peak that "
            "keeps it within\nits limit, 2880 for a state, 1024 for a joint, 16 for a band and for the sum; a "
            "family's largest band and sum beside\nbands     state   peak     joint   peak      band   peak     "
            "  sum   peak\n",
            order);
        std::vector<std::string> climbs, rows;
        std::vector<witness>     witnesses;
        for (const std::size_t bands : counts) {
            const walk                              t(bands, order);
            const layout_of_nodes                   n(t);
            const std::vector<family>               lists = families(bands - 1);
            std::array<std::vector<found>, k_kinds> ranked;
            char                                    line[256];
            std::snprintf(line, sizeof line, "%5zu", bands);
            std::string row = line;
            for (const family& each : lists) {
                std::array<double, k_kinds> top{};
                for (std::size_t i = 0; i < each.designs.size(); i += k_wide) {
                    const std::size_t          end = std::min(i + k_wide, each.designs.size());
                    const std::vector<corners> some(each.designs.begin() + static_cast<std::ptrdiff_t>(i),
                                                    each.designs.begin() + static_cast<std::ptrdiff_t>(end));
                    const most                 now = of_trees(t, some);
                    for (std::size_t j = 0; j < some.size(); ++j) {
                        for (std::size_t k = 0; k < k_kinds; ++k) {
                            ranked[k].push_back({now[k][j], some[j]});
                            top[k] = std::max(top[k], now[k][j]);
                        }
                    }
                }
                std::snprintf(line, sizeof line, " %7.2f %6.2f", top[k_band], top[k_sum]);
                row += line;
            }
            rows.push_back(row);
            std::printf("%5zu", bands);
            std::array<double, k_kinds> figures{};
            for (std::size_t kind : {std::size_t{k_state}, std::size_t{k_band}, std::size_t{k_sum}}) {
                std::vector<found>& all = ranked[kind];
                std::stable_sort(all.begin(), all.end(),
                                 [](const found& x, const found& y) { return x.figure > y.figure; });
                // The largest, the third, one from further down, and one drawn at random.
                std::array<found, 4> from = {all[0], all[2], all[all.size() / 8], {}};
                generator            draw(static_cast<std::uint32_t>(7000 + 10 * bands + kind));
                for (std::size_t s = 0; s + 1 < bands; ++s) {
                    from[3].at.push_back(anywhere(draw));
                }
                ordered(from[3].at, k_top);
                std::string             said;
                const found             best = bands == 2 && kind == k_state
                                                   ? from[0]
                                                   : climbed(t, kind, from, kind == k_state ? 128 : most_steps, said);
                const std::vector<word> g    = words_of(best.at);
                const at_rest           full = again(n, g);
                climbs.push_back(said);
                for (std::size_t k = 0; k < k_kinds; ++k) {
                    if ((k == kind || (k == k_joint && kind == k_band)) && full.worst[k].figure > figures[k]) {
                        figures[k] = full.worst[k].figure;
                    }
                }
                witnesses.push_back({bands, kind, g});
            }
            for (std::size_t k = 0; k < k_kinds; ++k) {
                std::printf("  %8.2f %6.3f", figures[k], k_limits[k] / figures[k]);
            }
            std::printf("\n");
            std::fflush(stdout);
        }
        std::printf(
            "the largest band and sum of each family of layouts: corners crowded at 0.49, 0.4535 and 0.4167; at "
            "the lowest;\nin two crowds, the lower there; spread evenly in the logarithm; thirds of an "
            "octave apart; an octave, 3/4,\n1/2, 1/6 and 1/12 apart; and bands spaced over 100 Hz to 10 kHz at "
            "48 kHz\nbands   top            bottom         parted         spread         thirds         other      "
            "    usual\n");
        for (const std::string& row : rows) {
            std::printf("%s\n", row.c_str());
        }
        std::printf("the climbs\n");
        for (const std::string& line : climbs) {
            if (!line.empty()) {
                std::printf("  %s\n", line.c_str());
            }
        }
        std::printf("the words of each largest, what it is of, and its worst input played through the integers\n");
        for (const witness& w : witnesses) {
            shown(order, w);
        }
        return 0;
    }

    // --- Moves -------------------------------------------------------------------------------------

    /// A move worked in `double`: a column an input, the ones before the move by age.
    struct moved {
        std::array<target, k_kinds>              worst;
        std::array<std::size_t, k_kinds>         when{}; ///< the frame after the move
        std::array<std::vector<double>, k_kinds> weights;
        std::size_t                              ages = 0;
    };

    /// Every value's row of weights in every frame of the move and `few` after it, every input counted.
    moved work(const layout_of_nodes& n, const std::vector<word>& from, const std::vector<word>& to, std::uint32_t ramp,
               std::size_t few) {
        const walk&         t = n.t;
        moved               out;
        std::vector<double> held;
        {
            const std::vector<four<double>> words = as_numbers<double>(fixed_words(from, t.order));
            std::vector<double>             ic(n.states()), v(t.values), y(t.bands);
            double                          largest = 0.0;
            for (double left = 1.0; left >= 1.0e-7 * largest && out.ages < 20000; ++out.ages) {
                frame(t, words, ic, out.ages == 0 ? 1.0 : 0.0, v, y.data());
                left = 0.0;
                for (const double x : ic) {
                    left = std::max(left, std::fabs(x));
                }
                largest = std::max(largest, left);
                held.insert(held.end(), ic.begin(), ic.end());
            }
        }
        const std::size_t   moving = ramp > 1 ? ramp - 1 : 0, frames = moving + few;
        const std::size_t   width = out.ages + frames;
        std::vector<double> ic(n.states() * width), v(t.values * width), sum(width);
        for (std::size_t i = 0; i < n.states(); ++i) {
            for (std::size_t a = 0; a < out.ages; ++a) {
                ic[i * width + a] = held[a * n.states() + i];
            }
        }
        std::vector<value> step;
        for (std::size_t s = 0; s < to.size(); ++s) {
            step.push_back(moving == 0 ? 0 : d::svf_ramp_step(from[s], to[s], ramp));
        }
        std::vector<four<double>> words = as_numbers<double>(fixed_words(to, t.order));
        for (std::size_t f = 0; f < frames; ++f) {
            const std::size_t used = out.ages + f + 1;
            const auto        look = [&](const target& what, const double* row) {
                double total = 0.0;
                for (std::size_t c = 0; c < used; ++c) {
                    total += std::fabs(row[c]);
                }
                if (total > out.worst[what.kind].figure) {
                    out.worst[what.kind]        = what;
                    out.worst[what.kind].figure = total;
                    out.when[what.kind]         = f;
                    out.weights[what.kind].assign(row, row + used);
                }
            };
            if (f <= moving) {
                std::vector<word> g;
                for (std::size_t s = 0; s < to.size(); ++s) {
                    g.push_back(
                        static_cast<word>(to[s] - catenae::shift_right(step[s] * static_cast<value>(moving - f), 30)));
                }
                words = as_numbers<double>(fixed_words(g, t.order));
            }
            std::fill_n(v.begin(), used, 0.0);
            v[used - 1] = 1.0;
            for (std::size_t o = 0; o < t.ops.size(); ++o) {
                const op&           p  = t.ops[o];
                const four<double>  w  = words[p.split * t.pairs + p.pair];
                const double* const v0 = &v[p.from * width];
                double* const       a  = &ic[2 * p.at * width];
                double* const       b  = a + width;
                double* const       y  = &v[p.to * width];
                double* const       h  = p.kind == part::split ? &v[p.to_high * width] : y;
                const double        by = p.kind == part::pass ? 2.0 * w.k : w.k;
                for (std::size_t c = 0; c < used; ++c) {
                    const double v1 = w.a1 * a[c] + w.a2 * (v0[c] - b[c]);
                    const double v2 = b[c] + w.g * v1;
                    const double hi = v0[c] - by * v1 - (p.kind == part::pass ? 0.0 : v2);
                    a[c]            = 2.0 * v1 - a[c];
                    b[c]            = 2.0 * v2 - b[c];
                    y[c]            = p.kind == part::split || p.kind == part::low ? v2 : hi;
                    if (p.kind == part::split) {
                        h[c] = hi;
                    }
                }
                look({k_state, 2 * p.at}, a);
                look({k_state, 2 * p.at + 1}, b);
                look({k_joint, n.low[o]}, y);
                if (p.kind == part::split) {
                    look({k_joint, n.low[o] + 1}, h);
                }
            }
            std::fill(sum.begin(), sum.end(), 0.0);
            for (std::size_t band = 0; band < t.bands; ++band) {
                const double* const y = &v[t.outs[band] * width];
                look({k_band, band}, y);
                for (std::size_t c = 0; c < used; ++c) {
                    sum[c] += y[c];
                }
            }
            look({k_sum, 0}, sum.data());
        }
        // The oldest first.
        for (std::vector<double>& w : out.weights) {
            std::reverse(w.begin(), w.begin() + static_cast<std::ptrdiff_t>(out.ages));
        }
        return out;
    }

    struct pair_of_designs {
        std::vector<word> from, to;
    };

    std::vector<pair_of_designs> read(const std::vector<std::string>& files, std::size_t bands) {
        std::vector<pair_of_designs> out;
        for (const std::string& file : files) {
            std::ifstream     in(file);
            const std::string own = std::to_string(bands) + " bands ";
            for (std::string line, words; std::getline(in, line);) {
                if (line.rfind(own, 0) != 0 || !std::getline(in, words)) {
                    continue;
                }
                pair_of_designs    m;
                std::istringstream each(words);
                bool               first = true;
                for (std::string one; each >> one;) {
                    if (one == "to") {
                        first = false;
                    }
                    else if (one != "from") {
                        (first ? m.from : m.to).push_back(static_cast<word>(std::stol(one)));
                    }
                }
                out.push_back(m);
            }
        }
        return out;
    }

    int moves(std::size_t order, std::uint32_t ramp, const std::vector<std::size_t>& counts,
              const std::vector<std::string>& files) {
        std::printf(
            "LR%zu, a design set over %u frames, 0 a step: the largest of each kind over some lists and the moves of",
            order, ramp);
        for (const std::string& file : files) {
            std::printf(" %s", file.c_str());
        }
        std::printf(
            ",\nfor an input of peak 1.0, the frame after the move, and the input's peak that keeps it within its "
            "limit\nbands     state (frame)   peak     joint (frame)   peak      band (frame)   peak       sum "
            "(frame)   peak\n");
        struct worst_of {
            std::size_t              bands, kind, when, ages;
            pair_of_designs          by;
            target                   what;
            std::vector<signed char> signs;
        };
        std::vector<worst_of> all;
        for (const std::size_t bands : counts) {
            const walk                    t(bands, order);
            const layout_of_nodes         n(t);
            std::array<worst_of, k_kinds> best{};
            // The climbs' moves, and each start of theirs to more goals: they climbed a state and a joint and not the
            // sum.
            std::vector<pair_of_designs> tried = read(files, bands);
            if (tried.empty()) {
                continue;
            }
            const std::vector<family> lists = families(bands - 1);
            for (std::size_t l = 0; l < lists.size(); ++l) {
                for (std::size_t i = 0; i < (ramp == 0 ? lists[l].designs.size() : l == 2 ? 0 : 1); ++i) {
                    tried.push_back({tried[0].from, words_of(lists[l].designs[i])});
                }
            }
            for (const pair_of_designs& m : tried) {
                const moved now = work(n, m.from, m.to, ramp, ramp == 0 ? 64 : 1024);
                for (std::size_t k = 0; k < k_kinds; ++k) {
                    if (now.worst[k].figure > best[k].what.figure) {
                        best[k] = {bands, k, now.when[k], now.ages, m, now.worst[k], signs_of(now.weights[k])};
                    }
                }
            }
            std::printf("%5zu", bands);
            for (const worst_of& w : best) {
                std::printf("  %8.2f (%5zu) %6.3f", w.what.figure, w.when, k_limits[w.kind] / w.what.figure);
            }
            std::printf("\n");
            std::fflush(stdout);
            for (const std::size_t k : {std::size_t{k_state}, std::size_t{k_band}, std::size_t{k_sum}}) {
                all.push_back(best[k]);
            }
        }
        std::printf(
            "the words of each largest, what it is of, and its worst input played through the integers, silence "
            "after it\n");
        for (const worst_of& w : all) {
            const walk            t(w.bands, order);
            const layout_of_nodes n(t);
            std::printf(
                "  %zu bands, %s %.3f, %s in frame %zu after %zu at rest, holds to %.4f\n    {%s} to\n    {%s}\n",
                w.bands, k_names[w.kind], w.what.figure, n.text(w.what).c_str(), w.when, w.ages,
                k_limits[w.kind] / w.what.figure, list(w.by.from).c_str(), list(w.by.to).c_str());
            about(t, w.by.from, w.by.to, ramp, w.ages, w.signs, w.what, 2000);
            std::fflush(stdout);
        }
        return 0;
    }

} // namespace room

int main(int argc, char** argv) {
    std::vector<std::size_t> counts;
    std::vector<std::string> files;
    for (int a = 4; a < argc; ++a) {
        if (argv[a][0] == '@') {
            files.emplace_back(argv[a] + 1);
        }
        else {
            counts.push_back(std::stoul(argv[a]));
        }
    }
    if (counts.empty()) {
        std::puts(
            "usage: room rest ORDER MOST BANDS... | room at ORDER 0 WORDS... | room moves ORDER RAMP BANDS... @FILE...");
        return 2;
    }
#if defined(__SSE2__)
    __builtin_ia32_ldmxcsr(__builtin_ia32_stmxcsr() | 0x8040u);
#endif
    const std::size_t order = std::stoul(argv[2]);
    if (std::string(argv[1]) == "at") {
        for (const std::size_t kind : {std::size_t{room::k_band}, std::size_t{room::k_sum}}) {
            room::shown(order, {counts.size() + 1, kind, {counts.begin(), counts.end()}});
        }
        return 0;
    }
    return std::string(argv[1]) == "rest"
               ? room::rest(order, std::stoul(argv[3]), counts)
               : room::moves(order, static_cast<std::uint32_t>(std::stoul(argv[3])), counts, files);
}
