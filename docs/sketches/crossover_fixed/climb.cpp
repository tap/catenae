// Copyright 2026 Timothy Place

/// @file climb.cpp
/// @brief A long search for the largest state and joint a crossover reaches as its design moves, under any
/// input of peak 1: from corners at or under a height to any others, in one step or over a ramp, once or by turns.
///
///   climb ORDER RAMP[/EVERY[xDESIGNS]] HEIGHT FIRST MOST BANDS... [@FILE]
///
/// RAMP is in frames, 0 a step; EVERY sets the two designs by turns, each that many frames after the other, until
/// what they reach has settled; with DESIGNS, a cycle of two designs to that many, each held EVERY frames or more, as
/// the climb finds best, from a longer list; HEIGHT is the highest corner before, 0.49 at most, and by turns of every
/// design; FIRST and MOST are the least and the most steps of a climb, 0 for none, what is printed then a list's alone;
/// and FILE is what an earlier run printed, whose moves at the same count of bands join the list.
///
/// Throwaway (docs/sketches/crossover_fixed). As in lin.py, the tree is linear while its words move, so the
/// most a node reaches is the sum of the magnitudes of the weights every input before it has there; here they
/// are in `float`, a column an input, over the words the fixed kernel runs, for the frames of the ramp and a few
/// after it. peaks.py works each largest one again in `double`, to 60,000 frames.
///
/// Four climbs run for each kind, moving the corners before and the ones after: two from the largest of a list,
/// the low corners at consecutive words from the lowest with none, one or more kept high; one from the largest
/// of the spreads; and one from corners drawn at random. Each is made twice as long until the largest of the four
/// gains less than 1 % by a doubling, twice running; a cycle's to the last, as they gain by jumps. What it prints is
/// the largest met and no bound.

#include <algorithm>
#include <cstring>
#include <fstream>
#include <numeric>
#include <random>
#include <sstream>
#include <string>

#include "walk.h"

namespace {

    using namespace sketch;

    constexpr float       k_floor = 1.0e-4F;
    constexpr float       k_top   = 0.49F;
    constexpr std::size_t k_lanes = 16;

    enum { k_state, k_joint, k_kinds };
    constexpr const char* k_names[k_kinds] = {"state", "joint"};

    using corners = std::vector<float>;

    /// The design at rest and the one set, or a cycle of them, the first at rest and the others set in order.
    struct move {
        std::vector<corners>       designs;
        std::vector<std::uint32_t> held; ///< how many frames each design of a cycle stands before the next is set
    };

    float corner_of(word g) {
        return static_cast<float>(std::atan(static_cast<double>(g) / 67108864.0) / 3.14159265358979323846);
    }

    word word_of(float f) {
        return g_word(static_cast<double>(f));
    }

    /// The corners in order, each in the range and with a word above the one under it, `f[i]` moved as little
    /// as that takes.
    void ordered(corners& f, float high) {
        std::sort(f.begin(), f.end());
        for (std::size_t i = 0; i < f.size(); ++i) {
            f[i] = std::clamp(f[i], k_floor, high);
            if (i > 0 && word_of(f[i]) <= word_of(f[i - 1])) {
                f[i] = std::max(corner_of(word_of(f[i - 1]) + 1), std::nextafter(f[i - 1], 1.0F));
                while (word_of(f[i]) <= word_of(f[i - 1])) {
                    f[i] = std::nextafter(f[i], 1.0F);
                }
            }
        }
        for (std::size_t i = f.size(); i-- > 0;) {
            const float under = i + 1 == f.size() ? high : f[i + 1];
            if (f[i] > under || (i + 1 < f.size() && word_of(f[i]) >= word_of(under))) {
                f[i] = i + 1 == f.size() ? high : std::min(corner_of(word_of(under) - 1), std::nextafter(under, 0.0F));
                while (i + 1 < f.size() && word_of(f[i]) >= word_of(under)) {
                    f[i] = std::nextafter(f[i], 0.0F);
                }
            }
        }
    }

    std::vector<word> words_of(const corners& f) {
        std::vector<word> g;
        for (const float x : f) {
            g.push_back(word_of(x));
        }
        return g;
    }

    /// The tree's weights: a row a memory or a value, a column an input, the ones after the move first.
    class weights {
        const walk&        m_t;
        std::size_t        m_width = 0;
        std::vector<float> m_ic, m_v;

      public:
        std::array<float, k_kinds> most{};

        explicit weights(const walk& t)
        : m_t(t) {}

        /// What the inputs before the move left, an age a column, until one has left 1e-5 of the largest or
        /// 4,096 are counted, after room for `after` inputs more. A start whose corners are low remembers longer: its
        /// figure is low by what the older ones weigh.
        void hold(const std::vector<four<float>>& words, std::size_t after) {
            std::vector<float> ic(2 * m_t.sections), v(m_t.values), y(m_t.bands), all;
            float              largest = 0.0F;
            std::size_t        ages    = 0;
            for (float now = 1.0F; now >= 1.0e-5F * largest && ages < 4096; ++ages) {
                frame(m_t, words, ic, ages == 0 ? 1.0F : 0.0F, v, y.data());
                now = 0.0F;
                for (const float x : ic) {
                    now = std::max(now, std::fabs(x));
                }
                largest = std::max(largest, now);
                all.insert(all.end(), ic.begin(), ic.end());
            }
            m_width = (after + ages + k_lanes - 1) / k_lanes * k_lanes;
            m_ic.assign(m_width * ic.size(), 0.0F);
            m_v.assign(m_width * m_t.values, 0.0F);
            for (std::size_t i = 0; i < ic.size(); ++i) {
                for (std::size_t a = 0; a < ages; ++a) {
                    m_ic[i * m_width + after + a] = all[a * ic.size() + i];
                }
            }
            most = {};
        }

        /// Drops the inputs that have left the memory less than `part` of the largest, and makes room, in front, for
        /// `after` inputs more.
        void trim(std::size_t after, float part) {
            const std::size_t  nodes = 2 * m_t.sections;
            std::vector<float> left(m_width);
            for (std::size_t i = 0; i < nodes; ++i) {
                for (std::size_t n = 0; n < m_width; ++n) {
                    left[n] = std::max(left[n], std::fabs(m_ic[i * m_width + n]));
                }
            }
            const float              least = part * *std::max_element(left.begin(), left.end());
            std::vector<std::size_t> kept;
            for (std::size_t n = 0; n < m_width; ++n) {
                if (left[n] > least) {
                    kept.push_back(n);
                }
            }
            const std::size_t  width = (after + kept.size() + k_lanes - 1) / k_lanes * k_lanes;
            std::vector<float> ic(width * nodes);
            for (std::size_t i = 0; i < nodes; ++i) {
                for (std::size_t n = 0; n < kept.size(); ++n) {
                    ic[i * width + after + n] = m_ic[i * m_width + kept[n]];
                }
            }
            m_ic    = std::move(ic);
            m_width = width;
            m_v.assign(m_width * m_t.values, 0.0F);
        }

        /// The frame at `words`, whose own input is the column `at`.
        void run(const std::vector<four<float>>& words, std::size_t at) {
            std::fill_n(m_v.begin(), m_width, 0.0F);
            m_v[at] = 1.0F;
            for (const op& p : m_t.ops) {
                const four<float>  w   = words[p.split * m_t.pairs + p.pair];
                const float* const v0  = &m_v[p.from * m_width];
                float* const       ic1 = &m_ic[2 * p.at * m_width];
                float* const       to  = &m_v[p.to * m_width];
                switch (p.kind) {
                case part::split:
                    section<true, true>(w, w.k, v0, ic1, ic1 + m_width, to, &m_v[p.to_high * m_width]);
                    break;
                case part::low:
                    section<true, false>(w, w.k, v0, ic1, ic1 + m_width, to, nullptr);
                    break;
                case part::high:
                    section<false, true>(w, w.k, v0, ic1, ic1 + m_width, nullptr, to);
                    break;
                case part::pass:
                    section<false, false>(w, 2.0F * w.k, v0, ic1, ic1 + m_width, nullptr, to);
                    break;
                }
            }
        }

      private:
        /// `Low` hands on v2 and `High` the high-pass, a split both; neither, the all-pass, `by` its 2 k.
        template <bool Low, bool High>
        void section(four<float> w, float by, const float* v0, float* ic1, float* ic2, float* low, float* high) {
            // A sum a lane, so that the figures are the same whatever vectors the compiler has.
            using lanes = std::array<float, k_lanes>;
            lanes one{}, two{}, lows{}, highs{};
            for (std::size_t n = 0; n < m_width; n += k_lanes) {
                lanes a, b, x, l, h;
                std::copy_n(ic1 + n, k_lanes, a.begin());
                std::copy_n(ic2 + n, k_lanes, b.begin());
                std::copy_n(v0 + n, k_lanes, x.begin());
                for (std::size_t j = 0; j < k_lanes; ++j) {
                    const float v1 = w.a1 * a[j] + w.a2 * (x[j] - b[j]);
                    l[j]           = b[j] + w.g * v1;
                    h[j]           = High ? x[j] - by * v1 - l[j] : x[j] - by * v1;
                    a[j]           = 2.0F * v1 - a[j];
                    b[j]           = 2.0F * l[j] - b[j];
                    one[j] += std::fabs(a[j]);
                    two[j] += std::fabs(b[j]);
                    lows[j] += std::fabs(l[j]);
                    highs[j] += std::fabs(h[j]);
                }
                std::copy_n(a.begin(), k_lanes, ic1 + n);
                std::copy_n(b.begin(), k_lanes, ic2 + n);
                if constexpr (Low) {
                    std::copy_n(l.begin(), k_lanes, low + n);
                }
                if constexpr (High || !Low) {
                    std::copy_n(h.begin(), k_lanes, high + n);
                }
            }
            const auto total = [](const lanes& each) {
                float sum = 0.0F;
                for (const float y : each) {
                    sum += y;
                }
                return sum;
            };
            most[k_state] = std::max({most[k_state], total(one), total(two)});
            most[k_joint] = std::max({most[k_joint], Low ? total(lows) : 0.0F, High || !Low ? total(highs) : 0.0F});
        }
    };

    using figures = std::array<float, k_kinds>;

    /// The most of each kind over the ramp's frames and the first few at the goal, by the kernel's law.
    figures reach(const walk& t, const move& m, std::uint32_t ramp) {
        constexpr std::size_t   few  = 12;
        const std::vector<word> from = words_of(m.designs[0]), to = words_of(m.designs[1]);
        const std::size_t       moving = ramp > 1 ? ramp - 1 : 0;
        weights                 w(t);
        w.hold(as_numbers<float>(fixed_words(from, t.order)), moving + few);
        std::vector<value> step;
        for (std::size_t s = 0; s < to.size(); ++s) {
            step.push_back(moving == 0 ? 0 : d::svf_ramp_step(from[s], to[s], ramp));
        }
        for (std::size_t n = 0; n < moving; ++n) {
            std::vector<word> g;
            for (std::size_t s = 0; s < to.size(); ++s) {
                g.push_back(
                    static_cast<word>(to[s] - catenae::shift_right(step[s] * static_cast<value>(moving - n), 30)));
            }
            w.run(as_numbers<float>(fixed_words(g, t.order)), n);
        }
        const std::vector<four<float>> goal = as_numbers<float>(fixed_words(to, t.order));
        for (std::size_t n = 0; n < few; ++n) {
            w.run(goal, moving + n);
        }
        return w.most;
    }

    /// The designs set by turns, a frame at a time: the words each frame runs, by the moving form's law.
    class turns {
        std::vector<std::vector<word>>        m_designs;
        std::vector<std::uint32_t>            m_held;
        std::size_t                           m_order, m_at  = 0;
        std::uint32_t                         m_ramp, m_left = 0, m_until = 0;
        std::vector<word>                     m_goal;
        std::vector<value>                    m_step;
        std::vector<std::vector<four<float>>> m_rest;
        std::vector<four<float>>              m_moving;

        std::vector<word> now() const {
            std::vector<word> g;
            for (std::size_t s = 0; s < m_goal.size(); ++s) {
                g.push_back(
                    static_cast<word>(m_goal[s] - catenae::shift_right(m_step[s] * static_cast<value>(m_left), 30)));
            }
            return g;
        }

      public:
        turns(const move& m, std::size_t order, std::uint32_t ramp)
        : m_held(m.held)
        , m_order(order)
        , m_ramp(ramp) {
            for (const corners& f : m.designs) {
                m_designs.push_back(words_of(f));
                m_rest.push_back(as_numbers<float>(fixed_words(m_designs.back(), order)));
            }
            m_goal = m_designs[0];
            m_step.resize(m_goal.size());
        }

        const std::vector<four<float>>& rest() const {
            return m_rest[0];
        }

        const std::vector<four<float>>& next() {
            if (m_until == 0) {
                const std::vector<word> from = now();

                m_at    = (m_at + 1) % m_designs.size();
                m_until = m_held[m_at];
                m_goal  = m_designs[m_at];
                m_left  = m_ramp;
                for (std::size_t s = 0; s < m_goal.size(); ++s) {
                    m_step[s] = m_ramp == 0 ? 0 : d::svf_ramp_step(from[s], m_goal[s], m_ramp);
                }
            }
            --m_until;
            if (m_left <= 1) {
                m_left = 0;
                return m_rest[m_at];
            }
            --m_left;
            m_moving = as_numbers<float>(fixed_words(now(), m_order));
            return m_moving;
        }
    };

    /// The most of each kind as the designs of `m` are set by turns, from a rest at the first: whole cycles of 64
    /// frames or more, until two in a row past the 256th frame change it by less than 0.2 %, or `most_frames`; an input
    /// that has left less than `part` of the largest is let go.
    figures reach_by_turns(const walk& t, const move& m, std::uint32_t ramp, float part, std::size_t most_frames,
                           bool& settled) {
        const std::size_t cycle = std::accumulate(m.held.begin(), m.held.end(), std::size_t{0});
        const std::size_t block = (64 + cycle - 1) / cycle * cycle;
        turns             design(m, t.order, ramp);
        weights           w(t);
        w.hold(design.rest(), 0);
        figures     most{}, was{};
        std::size_t still = 0, frames = 0;
        while (still < 2 && frames < most_frames) {
            w.trim(block, part);
            w.most = {};
            for (std::size_t n = 0; n < block; ++n) {
                w.run(design.next(), n);
            }
            frames += block;
            bool same = true;
            for (std::size_t k = 0; k < k_kinds; ++k) {
                same    = same && std::fabs(w.most[k] - was[k]) < 0.002F * was[k];
                most[k] = std::max(most[k], w.most[k]);
            }
            was   = w.most;
            still = same && frames >= 256 ? still + 1 : 0;
        }
        settled = settled && still == 2;
        return most;
    }

    corners crowded(std::size_t count, float high) {
        corners f(count);
        for (std::size_t i = count; i-- > 0;) {
            f[i] = i + 1 == count ? high : std::nextafter(f[i + 1], 0.0F);
        }
        ordered(f, high);
        return f;
    }

    /// `low` corners at consecutive words from the lowest, and the others crowded at `at`.
    corners parted(std::size_t count, std::size_t low, float at, float top) {
        corners f = crowded(count, std::min(at, top));
        std::fill_n(f.begin(), low, k_floor);
        ordered(f, top);
        return f;
    }

    /// The low corners at consecutive words with none to three kept high.
    std::vector<corners> crowds(std::size_t count, float top) {
        std::vector<corners> out;
        for (const float at : {0.1F, 0.2F, 0.25F, 0.3F, 0.34F, 0.38F, 0.42F, 0.45F, 0.47F, 0.485F, k_top}) {
            for (std::size_t high = 0; high <= std::min<std::size_t>(count, 3); ++high) {
                out.push_back(parted(count, count - high, at, top));
            }
        }
        return out;
    }

    /// The low corners at consecutive words, then one or two together between, then one to three kept high.
    std::vector<corners> middles(std::size_t count, float top) {
        std::vector<corners> out;
        for (const float at : {1.0e-3F, 3.0e-3F, 7.0e-3F, 0.015F, 0.03F, 0.06F, 0.12F, 0.2F, 0.3F, 0.4F}) {
            for (std::size_t between = 1; between <= 2; ++between) {
                for (std::size_t high = 1; high <= 3 && between + high <= count; ++high) {
                    corners f = parted(count, count - high, top, top);
                    std::fill_n(f.begin() + static_cast<std::ptrdiff_t>(count - high - between), between, at);
                    ordered(f, top);
                    out.push_back(f);
                }
            }
        }
        return out;
    }

    std::vector<corners> spreads(std::size_t count, float top) {
        std::vector<corners> out;
        for (const double low : {1.0e-4, 1.0e-3, 0.01, 0.1}) {
            for (const double high : {1.001e-4, 1.2e-4, 1.0e-3, 0.01, 0.1, 0.2, 0.3, 0.49}) {
                if (high > low) {
                    const std::vector<double> f = spread(count + 1, low, high);
                    out.emplace_back(f.begin(), f.end());
                    ordered(out.back(), top);
                }
            }
        }
        return out;
    }

    using generator = std::mt19937;

    double drawn(generator& draw) {
        return static_cast<double>(draw()) / 4294967296.0;
    }

    double normal(generator& draw) {
        return std::sqrt(-2.0 * std::log(1.0 - drawn(draw))) * std::cos(6.28318530717958647692 * drawn(draw));
    }

    /// A corner drawn evenly in the logarithm of f / (0.4901 - f), which spreads out both ends of the range.
    float anywhere(generator& draw) {
        return static_cast<float>(0.4901 / (1.0 + std::exp(8.5 - 17.0 * drawn(draw))));
    }

    /// One corner, or all of them, moved a little, by a word or two, against its neighbour, or anywhere.
    void stir(corners& f, float high, double size, generator& draw) {
        const std::size_t i    = draw() % f.size();
        const double      kind = drawn(draw);
        const auto        by   = [&](float x, double z) {
            const auto   at = static_cast<double>(x);
            const double u  = std::log(at / (0.4901 - at)) + z;
            return static_cast<float>(0.4901 / (1.0 + std::exp(-u)));
        };
        if (kind < 0.45) {
            f[i] = by(f[i], size * normal(draw));
        }
        else if (kind < 0.6) {
            const double z = size * normal(draw);
            for (std::size_t j = i; j < f.size(); ++j) {
                f[j] = by(f[j], z);
            }
        }
        else if (kind < 0.7) {
            f[i] = corner_of(word_of(f[i]) + static_cast<word>(draw() % 9) - 4);
        }
        else if (kind < 0.85) {
            f[i] = f[draw() % f.size()];
        }
        else {
            f[i] = anywhere(draw);
        }
        ordered(f, high);
    }

    struct climber {
        move      at;
        float     best = 0.0F;
        double    size = 0.4;
        generator draw;
    };

    /// What a search is of: how a design is set, and the height of the corners before.
    struct setting {
        std::uint32_t ramp, every;
        std::size_t   designs; ///< the most a cycle has, 0 for two at one even spacing
        float         high;
        bool*         settled;

        /// How high the corners after go: a design set again is one before.
        float top() const {
            return every == 0 ? k_top : high;
        }

        /// The most frames a design of a cycle is held.
        std::uint32_t longest() const {
            return std::max({4 * every, ramp, 64U});
        }

        figures of(const walk& t, const move& m) const {
            if (every == 0) {
                return reach(t, m, ramp);
            }
            return designs == 0 ? reach_by_turns(t, m, ramp, 1.0e-7F, 8192, *settled)
                                : reach_by_turns(t, m, ramp, 1.0e-5F, 2048, *settled);
        }
    };

    /// Corners in up to three crowds drawn at random: low ones at consecutive words from the lowest, some between, and
    /// the others crowded at the height.
    corners three_crowds(std::size_t count, float high, generator& draw) {
        const std::size_t low = draw() % (count + 1), between = draw() % (count - low + 1);
        corners           f     = parted(count, low + between, high, high);
        const float       at    = anywhere(draw);
        const auto        first = f.begin() + static_cast<std::ptrdiff_t>(low);
        std::fill_n(first, between, at);
        ordered(f, high);
        return f;
    }

    /// A cycle with one of its designs stirred, drawn again in crowds, held longer or shorter, set twice, left out or
    /// set at another place.
    void stir_cycle(move& m, const setting& how, double size, generator& draw) {
        const std::size_t i     = draw() % m.designs.size();
        const auto        at    = static_cast<std::ptrdiff_t>(i);
        const double      kind  = drawn(draw);
        const auto        spare = static_cast<double>(how.longest() - how.every);
        if (kind < 0.5) {
            stir(m.designs[i], how.high, size, draw);
        }
        else if (kind < 0.65) {
            m.designs[i] = three_crowds(m.designs[i].size(), how.high, draw);
        }
        else if (kind < 0.75) {
            const auto by = static_cast<std::int64_t>(draw() % 9) - 4;
            m.held[i] = static_cast<std::uint32_t>(std::clamp<std::int64_t>(m.held[i] + by, how.every, how.longest()));
        }
        else if (kind < 0.82) {
            m.held[i] = how.every + static_cast<std::uint32_t>(std::exp(drawn(draw) * std::log(spare + 1.0)) - 1.0);
        }
        else if (kind < 0.9 && m.designs.size() < how.designs) {
            const corners again = m.designs[i];
            m.designs.insert(m.designs.begin() + at, again);
            m.held.insert(m.held.begin() + at, how.ramp == 0 ? how.every : m.held[i]);
            m.designs[i] = drawn(draw) < 0.5 ? three_crowds(again.size(), how.high, draw) : again;
            stir(m.designs[i], how.high, size, draw);
        }
        else if (kind < 0.95 && m.designs.size() > 2) {
            m.designs.erase(m.designs.begin() + at);
            m.held.erase(m.held.begin() + at);
        }
        else {
            std::swap(m.designs[i], m.designs[draw() % m.designs.size()]);
        }
    }

    void climb(const walk& t, climber& c, std::size_t kind, const setting& how, std::size_t steps) {
        for (std::size_t n = 0; n < steps; ++n) {
            move next = c.at;
            if (how.designs != 0) {
                stir_cycle(next, how, c.size, c.draw);
            }
            else if (drawn(c.draw) < 0.25) {
                stir(next.designs[0], how.high, c.size, c.draw);
            }
            else {
                stir(next.designs[1], how.top(), c.size, c.draw);
            }
            const float now = how.of(t, next)[kind];
            if (now > c.best) {
                c.at   = next;
                c.best = now;
                c.size = std::min(1.0, c.size * 1.5);
            }
            else {
                c.size = c.size < 1.0e-3 ? 0.4 : c.size * 0.97;
            }
        }
    }

    struct search {
        const walk& t;
        setting     how;

        /// The first kind climbed: not the state of steps in a cycle, as a joint's limit is met first and shields it.
        std::size_t least() const {
            return how.designs != 0 && how.ramp == 0 ? k_joint : k_state;
        }

        /// The moves an earlier run ended on at this count of bands, each design held a ramp's length at the least.
        std::vector<move> earlier(const std::string& file) const {
            std::vector<move> out;
            std::ifstream     in(file);
            const std::string own = std::to_string(t.bands) + " bands ";
            for (std::string line, words; std::getline(in, line);) {
                if (line.rfind(own, 0) != 0 || !std::getline(in, words)) {
                    continue;
                }
                move               m;
                std::istringstream each(words);
                for (std::string one; each >> one && one != "held";) {
                    if (one == "from" || one == "to") {
                        m.designs.emplace_back();
                        m.held.push_back(std::max(how.every, how.ramp));
                    }
                    else {
                        m.designs.back().push_back(corner_of(static_cast<word>(std::stol(one))));
                    }
                }
                out.push_back(m);
            }
            return out;
        }

        /// Goals, each from the corners crowded at the height, with what they reach.
        struct listed {
            std::vector<move>    moves;
            std::vector<figures> most;
        };

        listed worked(const std::vector<corners>& to, const std::vector<move>& more = {}) const {
            listed out;
            for (const move& m : more) {
                out.moves.push_back(m);
                out.most.push_back(how.of(t, m));
            }
            for (const corners& f : to) {
                out.moves.push_back({{crowded(t.bands - 1, how.high), f}, {how.every, how.every}});
                out.most.push_back(how.of(t, out.moves.back()));
            }
            return out;
        }

        /// The goals from the largest to the least.
        static std::vector<climber> ranked(const listed& goals, std::size_t kind) {
            std::vector<climber> out;
            for (std::size_t i = 0; i < goals.moves.size(); ++i) {
                out.emplace_back();
                out.back().at   = goals.moves[i];
                out.back().best = goals.most[i][kind];
            }
            std::stable_sort(out.begin(), out.end(),
                             [](const climber& x, const climber& y) { return x.best > y.best; });
            return out;
        }

        /// A climber where chance puts it, before and after.
        climber drawn_one(generator draw, std::size_t kind) const {
            climber out;
            out.at   = {{corners(t.bands - 1), corners(t.bands - 1)}, {how.every, how.every}};
            out.draw = draw;
            for (std::size_t s = 0; s + 1 < t.bands; ++s) {
                out.at.designs[1][s] = anywhere(out.draw);
                out.at.designs[0][s] = anywhere(out.draw);
            }
            ordered(out.at.designs[1], how.top());
            ordered(out.at.designs[0], how.high);
            out.best = how.of(t, out.at)[kind];
            return out;
        }

        void run(const listed& crowd, const listed& spread, std::size_t kind, std::size_t first,
                 std::size_t most) const {
            const std::vector<climber> low    = ranked(crowd, kind);
            const std::vector<climber> wide   = ranked(spread, kind);
            const auto                 seed   = static_cast<std::uint32_t>(1000 * t.bands + 10 * kind);
            std::array<climber, 4>     climbs = {low[0], low[2], wide[0], drawn_one(generator(seed + 3), kind)};
            for (std::uint32_t c = 0; c < 3; ++c) {
                climbs[c].draw.seed(seed + c);
            }
            std::printf("%zu bands %s ramp %u ", t.bands, k_names[kind], how.ramp);
            if (how.designs != 0) {
                std::printf("cycle %zu of %u or more ", how.designs, how.every);
            }
            else if (how.every != 0) {
                std::printf("every %u ", how.every);
            }
            std::printf("from %g: crowds %.1f, spreads %.1f, drawn %.1f; climbed", static_cast<double>(how.high),
                        static_cast<double>(low[0].best), static_cast<double>(wide[0].best),
                        static_cast<double>(climbs[3].best));
            float       best = std::max(low[0].best, wide[0].best);
            std::size_t done = 0, still = 0;
            for (std::size_t to = first; to != 0 && to <= most && (still < 2 || how.designs != 0); to *= 2) {
                const float was = best;
                for (climber& c : climbs) {
                    climb(t, c, kind, how, to - done);
                    best = std::max(best, c.best);
                }
                done  = to;
                still = best < was * 1.01F ? still + 1 : 0;
                std::printf(" %zu: %.1f", done, static_cast<double>(best));
                std::fflush(nullptr);
            }
            std::printf(", each");
            for (const climber& c : climbs) {
                std::printf(" %.1f", static_cast<double>(c.best));
            }
            if (how.every != 0 && !*how.settled) {
                std::printf(", some not settled");
            }
            const move& top = std::max_element(climbs.begin(), climbs.end(), [](const climber& x, const climber& y) {
                                  return x.best < y.best;
                              })->at;
            std::printf("\n ");
            print("from", top.designs[0]);
            for (std::size_t i = 1; i < top.designs.size(); ++i) {
                print("to", top.designs[i]);
            }
            if (how.designs != 0) {
                std::printf(" held");
                for (const std::uint32_t frames : top.held) {
                    std::printf(" %u", frames);
                }
            }
            std::printf("\n");
            std::fflush(nullptr);
        }

      private:
        static void print(const char* name, const corners& f) {
            std::printf(" %s", name);
            for (const word g : words_of(f)) {
                std::printf(" %d", g);
            }
        }
    };

} // namespace

int main(int argc, char** argv) {
    if (argc < 7) {
        std::puts("usage: climb ORDER RAMP[/EVERY[xDESIGNS]] HEIGHT FIRST MOST BANDS... [@FILE]");
        return 2;
    }
#if defined(__SSE2__)
    __builtin_ia32_ldmxcsr(__builtin_ia32_stmxcsr() | 0x8040u);
#endif
    const std::string file = argv[argc - 1][0] == '@' ? argv[--argc] + 1 : "";
    for (int a = 6; a < argc; ++a) {
        const walk           t(std::stoul(argv[a]), std::stoul(argv[1]));
        const std::string    ramp    = argv[2];
        const std::size_t    slash   = ramp.find('/');
        const auto           every   = slash == std::string::npos ? 0 : std::stoul(ramp.substr(slash + 1));
        const std::size_t    by      = ramp.find('x');
        const std::size_t    designs = by == std::string::npos ? 0 : std::stoul(ramp.substr(by + 1));
        bool                 settled = true;
        const search         s{t,
                               {static_cast<std::uint32_t>(std::stoul(ramp)), static_cast<std::uint32_t>(every), designs,
                                std::strtof(argv[3], nullptr), &settled}};
        std::vector<corners> goals = crowds(t.bands - 1, s.how.top());
        if (designs != 0) {
            const std::vector<corners> more = middles(t.bands - 1, s.how.top());
            goals.insert(goals.end(), more.begin(), more.end());
        }
        const auto crowd  = s.worked(goals, s.earlier(file));
        const auto spread = s.worked(spreads(t.bands - 1, s.how.top()));
        for (std::size_t kind = s.least(); kind < k_kinds; ++kind) {
            s.run(crowd, spread, kind, std::stoul(argv[4]), std::stoul(argv[5]));
        }
    }
    return 0;
}
