/// @file report_range.cpp
/// What a design over a range reports (docs/design/control.md 6.8) against the library's own designs
/// at the corners inside the range: the latency's deviation, the tails and the residue over the
/// design's points against a dense set of corners, on float designs of one, two and four sections,
/// resting at either end. What the document quotes as `report_range`. Throwaway. The second
/// audit's check of the section as it then read is audit2/reports.cpp, which this grew from.
//
// Copyright 2026 Timothy Place
//
//   cmake -S docs/sketches/control -B build-control -DCMAKE_BUILD_TYPE=Release && cmake --build build-control -j 4
//   build-control/report_range

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "catenae/svf_design.h"

namespace {

using r = catenae::svf_response;

struct numbers {
    double      nominal = 0.0, deviation = 0.0, residue = 0.0;
    std::size_t tail = 0, practical = 0;
    double      g    = 0.0;
    bool        made = false;
};

struct what {
    r           response;
    const char* name;
    float       q, resonance, position, gain_db;
};

template <std::size_t N>
numbers at(const what& w, float f) {
    const auto made = catenae::svf_design<float, N>::make(catenae::svf_spec<float>{}
                                                              .with_response(w.response)
                                                              .with_frequency(f)
                                                              .with_q(w.q)
                                                              .with_resonance(w.resonance)
                                                              .with_position(w.position)
                                                              .with_gain_db(w.gain_db));
    numbers n;
    if (made) {
        n.made      = true;
        n.g         = static_cast<double>(made->rows()[0][0]);
        n.nominal   = static_cast<double>(made->latency().nominal);
        n.deviation = static_cast<double>(made->latency().deviation);
        n.residue   = static_cast<double>(made->flush_residue());
        n.tail      = made->tail_frames();
        n.practical = made->practical_tail_frames();
    }
    return n;
}

enum class extra { quarter, unit_g };

/// The design's points: the two ends, two to the octave below the upper end, and one more where the
/// range holds it: the corner at which the row's g is 1, which is a quarter of the rate for every
/// response but a shelf, or (as the section was audited) a quarter of the rate whatever the response.
/// `times` is what the row's g is of its corner's tangent.
std::vector<float> points(float low, float high, extra which, double times) {
    std::vector<float> at_these = {low, high};
    for (int j = 1; high * std::pow(2.0f, -0.5f * static_cast<float>(j)) > low; ++j) {
        at_these.push_back(high * std::pow(2.0f, -0.5f * static_cast<float>(j)));
    }
    const double pi = 3.14159265358979323846;
    const auto   at = which == extra::quarter ? 0.25f : static_cast<float>(std::atan(1.0 / times) / pi);
    if (low < at && at < high) {
        at_these.push_back(at);
    }
    return at_these;
}

struct over {
    double      deviation = 0.0, residue = 0.0, deviation_at = 0.0, residue_at = 0.0;
    std::size_t tail = 0, practical = 0;
};

over widest(const std::vector<float>& corners, const std::vector<numbers>& them, double rest_nominal) {
    over o;
    for (std::size_t i = 0; i < them.size(); ++i) {
        const double d = std::fabs(them[i].nominal - rest_nominal) + them[i].deviation;
        if (d > o.deviation) {
            o.deviation    = d;
            o.deviation_at = static_cast<double>(corners[i]);
        }
        if (them[i].residue > o.residue) {
            o.residue    = them[i].residue;
            o.residue_at = static_cast<double>(corners[i]);
        }
        o.tail      = std::max(o.tail, them[i].tail);
        o.practical = std::max(o.practical, them[i].practical);
    }
    return o;
}

struct tally {
    int         rows = 0, deviation_short = 0, residue_short = 0, tail_short = 0, practical_short = 0;
    double      worst_deviation = 1.0, worst_residue = 1.0, worst_tail = 1.0, worst_practical = 1.0;
    std::string deviation_row, residue_row, tail_row, practical_row;
};

constexpr int k_dense = 4000;

template <std::size_t N>
void row(const what& w, float low, float high, tally& t, bool print, extra which = extra::unit_g) {
    const numbers first = at<N>(w, low);
    if (!first.made) {
        return;
    }
    const std::vector<float> at_points = points(low, high, which, first.g / std::tan(3.14159265358979323846 * static_cast<double>(low)));
    std::vector<float>       dense;
    for (int i = 0; i <= k_dense; ++i) {
        dense.push_back(low * std::pow(high / low, static_cast<float>(i) / static_cast<float>(k_dense)));
    }
    std::vector<numbers> of_points, of_dense;
    for (const float f : at_points) {
        of_points.push_back(at<N>(w, f));
        if (!of_points.back().made) {
            return; // a range one of whose points make() refuses is not a row
        }
    }
    for (const float f : dense) {
        of_dense.push_back(at<N>(w, f));
        if (!of_dense.back().made) {
            return;
        }
    }
    for (const float rest : {low, high}) {
        const double nominal = at<N>(w, rest).nominal;
        const over   said = widest(at_points, of_points, nominal), need = widest(dense, of_dense, nominal);
        char         line[512];
        std::snprintf(line, sizeof line, "%zu sec %-10s Q %-6g res %g pos %-5g %+3g dB, %g to %g resting at %g", N, w.name,
                      static_cast<double>(w.q), static_cast<double>(w.resonance), static_cast<double>(w.position),
                      static_cast<double>(w.gain_db), static_cast<double>(low), static_cast<double>(high),
                      static_cast<double>(rest));
        ++t.rows;
        if (need.deviation > 1.001 * said.deviation) {
            ++t.deviation_short;
            if (need.deviation / said.deviation > t.worst_deviation) {
                t.worst_deviation = need.deviation / said.deviation;
                char more[256];
                std::snprintf(more, sizeof more, ": the points give %.4f frames, the corner %.5f needs %.4f (+%.2f %%)",
                              said.deviation, need.deviation_at, need.deviation,
                              100.0 * (need.deviation / said.deviation - 1.0));
                t.deviation_row = std::string(line) + more;
            }
        }
        if (need.residue > 1.001 * said.residue) {
            ++t.residue_short;
            if (need.residue / said.residue > t.worst_residue) {
                t.worst_residue = need.residue / said.residue;
                char more[256];
                std::snprintf(more, sizeof more, ": the points give %.3g, the corner %.6f has %.3g (%.3f times)", said.residue,
                              need.residue_at, need.residue, need.residue / said.residue);
                t.residue_row = std::string(line) + more;
            }
        }
        const auto frames = [&](std::size_t told, std::size_t needed, int& count, double& worst, std::string& where) {
            if (needed > told) {
                ++count;
                if (static_cast<double>(needed) / static_cast<double>(told) > worst) {
                    worst = static_cast<double>(needed) / static_cast<double>(told);
                    char more[128];
                    std::snprintf(more, sizeof more, ": the points give %zu frames, the range needs %zu (+%.2f %%)", told, needed,
                                  100.0 * (worst - 1.0));
                    where = std::string(line) + more;
                }
            }
        };
        frames(said.tail, need.tail, t.tail_short, t.worst_tail, t.tail_row);
        frames(said.practical, need.practical, t.practical_short, t.worst_practical, t.practical_row);
        if (print) {
            std::printf("    %s: deviation %.4f of %.4f at %.5f (+%.2f %%); residue %.3g of %.3g at %.6f (%.3f times); tail %zu of "
                        "%zu, practical %zu of %zu\n",
                        line, said.deviation, need.deviation, need.deviation_at,
                        100.0 * (need.deviation / said.deviation - 1.0), said.residue, need.residue, need.residue_at,
                        need.residue / said.residue, said.tail, need.tail, said.practical, need.practical);
        }
    }
}

void close(const char* title, const tally& t) {
    std::printf("  %s: %d rows; short by more than 0.1 %%: the deviation in %d, the residue in %d; short at all: the exact "
                "tail in %d, the practical tail in %d\n",
                title, t.rows, t.deviation_short, t.residue_short, t.tail_short, t.practical_short);
    if (t.deviation_short > 0) {
        std::printf("    the deviation's worst: %s\n", t.deviation_row.c_str());
    }
    if (t.residue_short > 0) {
        std::printf("    the residue's worst: %s\n", t.residue_row.c_str());
    }
    if (t.tail_short > 0) {
        std::printf("    the exact tail's worst: %s\n", t.tail_row.c_str());
    }
    if (t.practical_short > 0) {
        std::printf("    the practical tail's worst: %s\n", t.practical_row.c_str());
    }
}

const float k_ranges[][2] = {{0.1f, 0.4f},   {0.15f, 0.35f}, {0.2119f, 0.42379f}, {0.3f, 0.4f},  {0.2f, 0.3f},
                             {0.15f, 0.4f},  {0.1f, 0.3f},   {0.2f, 0.4f},        {0.1f, 0.27f}, {0.01f, 0.1f},
                             {0.02f, 0.08f}, {0.05f, 0.45f}};

} // namespace

int main() {
    std::printf("== report_range: float designs from the library's make(); 'the points' are a range's two ends, two to the octave\n"
                "   below the upper one and the corner at which the row's g is 1 where the range holds it (a quarter of the rate\n"
                "   but for a shelf); 'needed' is over %d corners of the range\n",
                k_dense + 1);

    std::printf("  rows the document quotes:\n");
    tally none;
    row<1>({r::lowpass, "low-pass", 0.7071f, 0.0f, 0.0f, 0.0f}, 0.1f, 0.4f, none, true);
    row<1>({r::lowpass, "low-pass", 10.0f, 0.0f, 0.0f, 0.0f}, 0.1f, 0.4f, none, true);
    row<1>({r::bandpass, "band-pass", 10.0f, 0.0f, 0.0f, 0.0f}, 0.05f, 0.45f, none, true);
    row<1>({r::bandpass, "band-pass", 0.5f, 0.0f, 0.0f, 0.0f}, 0.2119f, 0.42379f, none, true);
    row<1>({r::bandpass, "band-pass", 2.0f, 0.0f, 0.0f, 0.0f}, 0.15f, 0.35f, none, true);
    row<1>({r::bandpass, "band-pass", 0.7071f, 0.0f, 0.0f, 0.0f}, 0.3f, 0.4f, none, true);
    row<1>({r::lowpass, "low-pass", 0.5f, 0.0f, 0.0f, 0.0f}, 0.2f, 0.3f, none, true);
    row<2>({r::bandpass, "band-pass", 0.7071f, 0.0f, 0.0f, 0.0f}, 0.15f, 0.35f, none, true);
    row<4>({r::bandpass, "band-pass", 0.7071f, 0.0f, 0.0f, 0.0f}, 0.15f, 0.35f, none, true);
    row<4>({r::allpass, "all-pass", 0.7071f, 0.0f, 0.0f, 0.0f}, 0.2f, 0.3f, none, true);
    std::printf("  a shelf, the extra point at a quarter of the rate, as the section was audited, and then where its row's g is 1:\n");
    for (const extra which : {extra::quarter, extra::unit_g}) {
        row<1>({r::low_shelf, "low shelf", 0.5f, 0.0f, 0.0f, 24.0f}, 0.15f, 0.4f, none, true, which);
        row<1>({r::high_shelf, "high shelf", 0.5f, 0.0f, 0.0f, 12.0f}, 0.1f, 0.3f, none, true, which);
    }

    const struct {
        r           response;
        const char* name;
        float       gain_db;
    } plain[] = {{r::lowpass, "low-pass", 0.0f}, {r::highpass, "high-pass", 0.0f}, {r::bandpass, "band-pass", 0.0f},
                 {r::notch, "notch", 0.0f},      {r::allpass, "all-pass", 0.0f},   {r::peak, "peak", 0.0f},
                 {r::bell, "bell", 12.0f}};

    tally one;
    for (const auto& p : plain) {
        for (const float q : {0.5f, 0.7071f, 2.0f, 10.0f, 50.0f}) {
            for (const auto& range : k_ranges) {
                row<1>({p.response, p.name, q, 0.0f, 0.0f, p.gain_db}, range[0], range[1], one, false);
            }
        }
    }
    close("one section, seven responses, Q 0.5 to 50, twelve ranges, resting at either end", one);

    tally morph;
    for (const float position : {0.125f, 0.375f, 0.5f, 0.625f, 0.875f}) {
        for (const float q : {0.5f, 0.7071f, 2.0f, 10.0f}) {
            for (const auto& range : k_ranges) {
                row<1>({r::morph, "morph", q, 0.0f, position, 0.0f}, range[0], range[1], morph, false);
            }
        }
    }
    close("one section, a morph at five positions", morph);

    for (const extra which : {extra::quarter, extra::unit_g}) {
        tally shelves;
        for (const float gain : {-24.0f, -12.0f, -6.0f, 6.0f, 12.0f, 24.0f}) {
            for (const float q : {0.5f, 0.7071f, 2.0f, 10.0f}) {
                for (const auto& range : k_ranges) {
                    row<1>({r::low_shelf, "low shelf", q, 0.0f, 0.0f, gain}, range[0], range[1], shelves, false, which);
                    row<1>({r::high_shelf, "high shelf", q, 0.0f, 0.0f, gain}, range[0], range[1], shelves, false, which);
                }
            }
        }
        close(which == extra::quarter ? "one section, the two shelves at six gains, the extra point at a quarter of the rate, as audited"
                                      : "the same, the extra point where the row's g is 1", shelves);
    }

    tally two, four;
    for (const auto& p : plain) {
        if (p.response == r::bell) {
            continue; // refused at two or four sections
        }
        for (const float resonance : {0.0f, 0.5f, 1.0f}) {
            for (const auto& range : k_ranges) {
                row<2>({p.response, p.name, 0.7071f, resonance, 0.0f, 0.0f}, range[0], range[1], two, false);
                row<4>({p.response, p.name, 0.7071f, resonance, 0.0f, 0.0f}, range[0], range[1], four, false);
            }
        }
    }
    close("two sections, six responses at three resonances", two);
    close("four sections, the same", four);
    return 0;
}
