// Copyright 2026 Timothy Place

/// @file held.cpp
/// @brief `held PEAK STEPS`: the most a state and a joint come to in the kernel's integers, their limits on, as a
/// design is set in one step, once or by turns, under inputs of peak PEAK searched for it.
///
/// Throwaway (docs/sketches/crossover_fixed). peaks.py works the tree with no limit, whose worst input may pass a
/// joint before it reaches a state. Here the moves are the ones of out/climb-step-lr*.txt, or of
/// out/climb-turn-lr*.txt and out/climb-cycle-lr*.txt with designs set by turns, read on standard input after a line
/// `LR4` or `LR8`. For each, the three nodes and frames an input weighs most in, with no limit (by turns, over 384
/// frames), give three inputs of plus and minus the peak; each runs through the integers and then has its signs turned
/// one or a few at a time, STEPS times, whatever makes the state larger kept. What it prints is the largest met and no
/// bound.

#include <functional>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <utility>

#include "walk.h"

namespace {

    using namespace sketch;

    constexpr std::size_t k_after = 24;  ///< frames looked at from a move made once
    constexpr std::size_t k_turns = 384; ///< and by turns, whole turns of these at the least

    struct move {
        std::size_t                    bands, order;
        std::vector<std::vector<word>> designs;
        std::vector<std::size_t>       held; ///< how long each stands by turns, empty for a move made once
    };

    /// A line "N bands ..." and the words under it, the order from the line before them all.
    std::vector<move> moves(std::istream& in) {
        std::vector<move> out;
        std::string       line;
        std::size_t       order = 0;
        while (std::getline(in, line)) {
            if (line.rfind("LR", 0) == 0) {
                order = std::stoul(line.substr(2));
                continue;
            }
            const std::size_t every = line.find("every ");
            move              m{std::stoul(line), order, {}, {}};
            if (every != std::string::npos) {
                m.held.assign(2, std::stoul(line.substr(every + 6)));
            }
            if (!std::getline(in, line)) {
                break;
            }
            std::istringstream words(line);
            bool               frames = false;
            for (std::string one; words >> one;) {
                if (one == "from" || one == "to") {
                    m.designs.emplace_back();
                }
                else if (one == "held") {
                    frames = true;
                }
                else if (frames) {
                    m.held.push_back(std::stoul(one));
                }
                else {
                    m.designs.back().push_back(static_cast<word>(std::stol(one)));
                }
            }
            out.push_back(m);
        }
        return out;
    }

    struct reached {
        value state = 0, joint = 0;
    };

    /// Everything one move's runs share.
    class player {
        walk                                 m_t;
        std::vector<std::vector<four<word>>> m_designs;
        std::vector<std::size_t>             m_runs; ///< the design each frame from the first move runs
        std::vector<value>                   m_ic, m_v, m_y;
        std::size_t                          m_frames;
        std::vector<std::vector<double>>     m_held;

        /// The memory an impulse before the move leaves, by its age, until one leaves 1e-5 of the largest.
        void remember() {
            const std::vector<four<double>> from = as_numbers<double>(m_designs[0]);
            std::vector<double>             ic(m_ic.size()), v(m_t.values), y(m_t.bands);
            double                          largest = 0.0;
            for (double now = 1.0; now >= 1.0e-5 * largest; m_held.push_back(ic)) {
                frame(m_t, from, ic, m_held.empty() ? 1.0 : 0.0, v, y.data());
                now = 0.0;
                for (const double x : ic) {
                    now = std::max(now, std::fabs(x));
                }
                largest = std::max(largest, now);
            }
            ages = m_held.size();
        }

        /// `take` given each input, the frames after it and its weights in every state there.
        template <typename Take>
        void weigh(Take&& take) {
            std::vector<std::vector<four<double>>> designs;
            for (const std::vector<four<word>>& w : m_designs) {
                designs.push_back(as_numbers<double>(w));
            }
            std::vector<double> v(m_t.values), y(m_t.bands);
            for (std::size_t p = 0; p < ages + m_frames; ++p) {
                std::vector<double> ic = p < ages ? m_held[ages - 1 - p] : std::vector<double>(m_ic.size());
                for (std::size_t n = p < ages ? 0 : p - ages; n < m_frames; ++n) {
                    frame(m_t, designs[m_runs[n]], ic, p == ages + n ? 1.0 : 0.0, v, y.data());
                    take(p, n, ic);
                }
            }
        }

      public:
        std::size_t ages = 0;

        explicit player(const move& m)
        : m_t(m.bands, m.order)
        , m_ic(2 * m_t.sections)
        , m_v(m_t.values)
        , m_y(m_t.bands) {
            for (const std::vector<word>& g : m.designs) {
                m_designs.push_back(fixed_words(g, m.order));
            }
            if (m.held.empty()) {
                m_runs.assign(k_after, 1);
            }
            while (m_runs.size() < k_turns && !m.held.empty()) {
                for (std::size_t i = 1; i <= m.held.size(); ++i) {
                    m_runs.insert(m_runs.end(), m.held[i % m.held.size()], i % m.held.size());
                }
            }
            m_frames = m_runs.size();
        }

        /// The inputs of most weight in a state at a frame from the move, the three largest, as signs. Every input's
        /// weight is taken twice: the sums of their magnitudes, then the signs of the three largest.
        std::vector<std::vector<int>> seeds() {
            const std::size_t nodes = m_ic.size();
            remember();
            std::vector<std::pair<double, std::size_t>> totals(m_frames * nodes);
            for (std::size_t i = 0; i < totals.size(); ++i) {
                totals[i].second = i;
            }
            weigh([&](std::size_t, std::size_t n, const std::vector<double>& ic) {
                for (std::size_t i = 0; i < nodes; ++i) {
                    totals[n * nodes + i].first += std::fabs(ic[i]);
                }
            });
            std::partial_sort(totals.begin(), totals.begin() + 3, totals.end(), std::greater<>());
            std::vector<std::vector<int>> out(3, std::vector<int>(ages + m_frames, 1));
            weigh([&](std::size_t p, std::size_t n, const std::vector<double>& ic) {
                for (std::size_t s = 0; s < 3; ++s) {
                    if (totals[s].second / nodes == n && ic[totals[s].second % nodes] < 0.0) {
                        out[s][p] = -1;
                    }
                }
            });
            return out;
        }

        reached play(const std::vector<int>& signs, value peak) {
            reached out;
            std::fill(m_ic.begin(), m_ic.end(), 0);
            for (std::size_t n = 0; n < signs.size(); ++n) {
                const value x = signs[n] * peak;
                if (n < ages) {
                    frame(m_t, m_designs[0], m_ic, x, m_v, m_y.data());
                    continue;
                }
                frame(m_t, m_designs[m_runs[n - ages]], m_ic, x, m_v, m_y.data());
                for (const value v : m_ic) {
                    out.state = std::max(out.state, std::abs(v));
                }
                for (const value v : m_v) {
                    out.joint = std::max(out.joint, std::abs(v));
                }
            }
            return out;
        }
    };

    /// `signs` with one to three turned, among the latest inputs as often as among them all.
    std::vector<int> turned(std::vector<int> signs, std::mt19937& draw) {
        const std::size_t span = draw() % 2 == 0 ? std::min<std::size_t>(64, signs.size()) : signs.size();
        for (std::size_t turns = 1 + draw() % 3; turns-- > 0;) {
            int& one = signs[signs.size() - 1 - draw() % span];
            one      = -one;
        }
        return signs;
    }

    /// What the inputs `signs` start from come to after `steps` turns, each kept where the state is as large.
    reached climb(player& p, std::vector<int> signs, value peak, std::size_t steps, std::mt19937& draw) {
        reached at = p.play(signs, peak);
        for (std::size_t s = 0; s < steps; ++s) {
            std::vector<int> next = turned(signs, draw);
            const reached    now  = p.play(next, peak);
            if (now.state >= at.state) {
                at    = now;
                signs = std::move(next);
            }
        }
        return at;
    }

} // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::puts("usage: held PEAK STEPS <moves");
        return 2;
    }
    const double      peak  = std::strtod(argv[1], nullptr);
    const auto        full  = static_cast<value>(std::llround(peak * 134217727.0)) << k_below;
    const std::size_t steps = std::stoul(argv[2]);
    const double      unit  = std::ldexp(1.0, 27 + k_below);
    std::printf(
        "The integers, limits on, inputs within %g: the most a state and a joint come to in the %zu frames from a step, "
        "or in %zu\nor more of designs set by turns, each held the frames listed, in units of 1.0, where a state is held at 2880 "
        "and a joint at 1024;\nover %zu turns of the signs of each of three inputs\n"
        "order bands   the unlimited tree's input   after the turns   the joint there   held\n",
        peak, k_after, k_turns, steps);
    for (const move& m : moves(std::cin)) {
        player       p(m);
        std::mt19937 draw(static_cast<std::uint32_t>(100 * m.order + m.bands));
        reached      first, best;
        for (const std::vector<int>& signs : p.seeds()) {
            const reached at = p.play(signs, full), after = climb(p, signs, full, steps, draw);
            first = at.state > first.state ? at : first;
            best  = after.state > best.state ? after : best;
        }
        std::printf("LR%-3zu %5zu %28.1f %17.1f %17.1f  ", m.order, m.bands, static_cast<double>(first.state) / unit,
                    static_cast<double>(best.state) / unit, static_cast<double>(best.joint) / unit);
        for (const std::size_t frames : m.held) {
            std::printf(" %zu", frames);
        }
        std::printf("%s\n", best.state >= d::k_svf_state_limit<value> ? "   HELD" : "");
        std::fflush(nullptr);
    }
    return 0;
}
