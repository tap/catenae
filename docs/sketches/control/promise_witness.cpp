/// @file promise_witness.cpp
/// The witness the model's `promise` finds (docs/design/control.md 6.6), against the library: a
/// q15 morph cascade of two sections over a range the count accepts. The count's points, each
/// given to the library's own make(); then make() at 20,001 corners inside the range; then the
/// sketch's controlled stage over the design's own rows, its g held at the middle of the corners
/// make() refuses, on the worst input of the state whose sum of magnitudes is the largest, found
/// from the integer kernel's own impulse response. What the document quotes as `promise_witness`.
/// Throwaway.
//
// Copyright 2026 Timothy Place
//
//   cmake -S docs/sketches/control -B build-control -DCMAKE_BUILD_TYPE=Release && cmake --build build-control -j 4
//   build-control/promise_witness                       # the model's witness
//   build-control/promise_witness 0.9775 0.08 0.05 0.25 # a resonance, a position and a range of one's own

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <vector>

#include "catenae/catenae.h"
#include "control_sketch.h"

namespace {

using S = catenae::q15;

auto design(float resonance, float position, double f) {
    return catenae::svf_design<S, 2>::make(catenae::svf_spec<S>{}
                                               .with_response(catenae::svf_response::morph)
                                               .with_resonance(resonance)
                                               .with_position(position)
                                               .with_frequency(static_cast<float>(f)));
}

/// 6.6's points: the two ends, two to the octave below the upper end, each fraction of the rate to
/// 24ths (a morph's row has its g at the corner's own tangent), and a side point a 64th of an
/// octave from a fraction, each where it is inside the range.
std::vector<double> count_points(double low, double high) {
    std::vector<double> points = {low, high};
    for (int j = 1; high * std::pow(2.0, -0.5 * j) > low; ++j) {
        points.push_back(high * std::pow(2.0, -0.5 * j));
    }
    const double side = std::pow(2.0, 1.0 / 64.0);
    for (int q = 3; q <= 24; ++q) {
        for (int p = 1; 2 * p < q; ++p) {
            if (std::gcd(p, q) == 1) {
                const double f = static_cast<double>(p) / q;
                for (const double v : {f / side, f, f * side}) {
                    if (low < v && v < high) {
                        points.push_back(v);
                    }
                }
            }
        }
    }
    std::sort(points.begin(), points.end());
    return points;
}

} // namespace

int main(int argc, char** argv) {
    const float  resonance = argc > 1 ? static_cast<float>(std::atof(argv[1])) : 0.9775151065168757f;
    const float  position  = argc > 2 ? static_cast<float>(std::atof(argv[2])) : 0.08f;
    const double low       = argc > 3 ? std::atof(argv[3]) : 0.05378522241143229;
    const double high      = argc > 4 ? std::atof(argv[4]) : 0.2549250977673297;
    std::printf("== promise_witness: a q15 morph of two sections, resonance %.9g, position %g, over %.6f to %.6f of the rate\n",
                static_cast<double>(resonance), static_cast<double>(position), low, high);

    const std::vector<double> points   = count_points(low, high);
    std::size_t               accepted = 0;
    for (const double f : points) {
        accepted += design(resonance, position, f) ? 1u : 0u;
    }
    std::printf("  make() accepts %zu of the count's %zu points\n", accepted, points.size());

    const int corners = 20000;
    int       refused = 0;
    double    first = 0.0, last = 0.0;
    for (int i = 0; i <= corners; ++i) {
        const double f = low * std::pow(high / low, static_cast<double>(i) / corners);
        if (!design(resonance, position, f)) {
            first = refused == 0 ? f : first;
            last  = f;
            ++refused;
        }
    }
    if (refused == 0) {
        std::printf("  make() refuses none of %d corners inside\n", corners + 1);
        return 0;
    }
    const double middle = 0.5 * (first + last);
    std::printf("  make() refuses %d of %d corners inside, %.6f to %.6f\n", refused, corners + 1, first, last);

    // The kernel at the middle of what make() refuses: the rows of the design at the range's lower
    // end, which make() accepts, and g itself the control, held.
    const auto made = design(resonance, position, low);
    if (!made) {
        return 0;
    }
    using filter = sketch::controlled<S, 1, 2>;
    const auto   word = static_cast<std::int32_t>(std::lround(std::tan(3.14159265358979323846 * middle) * 67108864.0)); // Q5.26
    const filter f{made->rows(), 1, 2147483647};
    const std::size_t frames = 120000, memory = 20000;
    const double      full   = 33554432.0; // 2^25: a full scale of a q15 state

    // Each state's impulse response, from the kernel itself, under an impulse of half of full scale.
    static filter::state st{};
    f.reset(st);
    std::vector<std::vector<double>> h(4, std::vector<double>(memory));
    std::vector<double>              sum(4, 0.0);
    for (std::size_t n = 0; n < memory; ++n) {
        const std::int16_t x = n == 0 ? 16384 : 0;
        std::int16_t       y = 0;
        f.run<sketch::how::g_itself>(st, &x, &word, &y, 1);
        for (std::size_t s = 0; s < 4; ++s) {
            h[s][n] = static_cast<double>(st.ic[0][s / 2][s % 2]) / full / 0.5;
            sum[s] += std::fabs(h[s][n]);
        }
    }
    const std::size_t worst = static_cast<std::size_t>(std::max_element(sum.begin(), sum.end()) - sum.begin());
    std::printf("  the kernel's four states at the corner %.6f (g the word %d): the sums of magnitudes of their impulse responses "
                "%.3f, %.3f, %.3f and %.3f full scales (the limit is 45)\n",
                middle, word, sum[0], sum[1], sum[2], sum[3]);

    std::vector<std::int16_t> x(frames);
    for (std::size_t n = 0; n < frames; ++n) {
        x[n] = h[worst][(frames - 1 - n) % memory] >= 0.0 ? 32767 : -32768;
    }
    f.reset(st);
    const std::int32_t limit = catenae::detail::k_svf_state_limit<std::int32_t>;
    std::size_t        at    = 0;
    double             top   = 0.0;
    for (std::size_t n = 0; n < frames; ++n) {
        std::int16_t y = 0;
        f.run<sketch::how::g_itself>(st, &x[n], &word, &y, 1);
        const std::int32_t v = st.ic[0][worst / 2][worst % 2];
        at += (v >= limit || v <= -limit) ? 1u : 0u;
        top = std::fmax(top, std::fabs(static_cast<double>(v)) / full);
    }
    std::printf("  on the worst input of section %zu's ic%zu, g held there: the state reaches %.3f full scales and is at its limit "
                "in %zu of %zu frames\n",
                worst / 2 + 1, worst % 2 + 1, top, at, frames);
    return 0;
}
