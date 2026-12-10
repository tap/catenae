/// @file shelf.cpp
/// The second audit's check of 6.6's count on a shelf, whose row's g is the corner's times or over
/// sqrt(A) (6.5). The count's points for a range, as 6.6 words them, each given to the library's
/// own q31 make(); then make() at 6,001 corners inside the range; then the sketch's controlled
/// stage over the shelf's own rows, its g held at the corner in the middle of those make()
/// refuses, on each state's worst input. Throwaway; audit2_checks.py builds and runs it.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <vector>

#include "catenae/catenae.h"
#include "control_sketch.h"

namespace {

using S = catenae::q31;
using r = catenae::svf_response;

auto design(r response, float gain_db, float q, double f) {
    return catenae::svf_design<S, 1>::make(
        catenae::svf_spec<S>{}.with_response(response).with_gain_db(gain_db).with_q(q).with_frequency(static_cast<float>(f)));
}

/// 6.6's points: the two ends, two to the octave below the upper end, each fraction of the rate to
/// 24ths inside the range, and a side point a 64th of an octave from a fraction where it is inside.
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

void run(r response, const char* name, float gain_db, float q, double low, double high) {
    const double factor = std::pow(10.0, static_cast<double>(gain_db) / 80.0); // sqrt(A)
    const double times  = response == r::high_shelf ? factor : 1.0 / factor;
    std::printf("  q31 %s of %+g dB, Q %g, over %g to %g of the rate (its row's g is the corner's times %.6f):\n", name,
                static_cast<double>(gain_db), static_cast<double>(q), low, high, times);
    const std::vector<double> points = count_points(low, high);
    std::size_t               accepted = 0;
    for (const double f : points) {
        accepted += design(response, gain_db, q, f) ? 1u : 0u;
    }
    std::printf("    make() accepts %zu of the count's %zu points\n", accepted, points.size());
    const int   corners = 6000;
    int         refused = 0;
    double      first = 0.0, last = 0.0;
    for (int i = 0; i <= corners; ++i) {
        const double f = low * std::pow(high / low, static_cast<double>(i) / corners);
        if (!design(response, gain_db, q, f)) {
            first = refused == 0 ? f : first;
            last  = f;
            ++refused;
        }
    }
    if (refused == 0) {
        std::printf("    make() refuses none of %d corners inside\n", corners + 1);
        return;
    }
    const double middle = 0.5 * (first + last);
    std::printf("    make() refuses %d of %d corners inside, %.6f to %.6f; the row's g is 1, its poles at a quarter of the rate, "
                "at the corner %.6f\n",
                refused, corners + 1, first, last, std::atan(1.0 / times) / 3.14159265358979323846);

    // The kernel at the middle of what make() refuses: the rows of the design at the range's lower
    // end, which make() accepts, and g itself the control, held.
    const auto made = design(response, gain_db, q, low);
    if (!made) {
        return;
    }
    using filter = sketch::controlled<S, 1, 1>;
    const double g = times * std::tan(3.14159265358979323846 * middle), k = 1.0 / static_cast<double>(q);
    const auto   word = static_cast<std::int32_t>(std::lround(g * 67108864.0)); // Q5.26
    const filter f{made->rows(), 1, 2147483647};
    const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1;
    const std::size_t frames = 120000, memory = 20000;
    for (int which = 0; which < 2; ++which) {
        std::vector<double> h(memory);
        double              ic1 = 0.0, ic2 = 0.0, sum = 0.0;
        for (std::size_t n = 0; n < memory; ++n) {
            const double v1 = a1 * ic1 + a2 * ((n == 0 ? 1.0 : 0.0) - ic2);
            const double v2 = ic2 + g * v1;
            ic1             = 2.0 * v1 - ic1;
            ic2             = 2.0 * v2 - ic2;
            h[n]            = which == 0 ? ic1 : ic2;
            sum            += std::fabs(h[n]);
        }
        std::vector<std::int32_t> x(frames), c(frames, word), y(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            x[n] = h[(frames - 1 - n) % memory] >= 0.0 ? 2147483647 : -2147483647 - 1;
        }
        static filter::state st{};
        f.reset(st);
        const std::int64_t limit = catenae::detail::k_svf_state_limit<std::int64_t>;
        std::size_t        at    = 0;
        double             top   = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            f.run<sketch::how::g_itself>(st, &x[n], &c[n], &y[n], 1);
            const std::int64_t v = st.ic[0][0][static_cast<std::size_t>(which)];
            at += (v >= limit || v <= -limit) ? 1u : 0u;
            top = std::fmax(top, std::fabs(static_cast<double>(v)) / 36028797018963968.0); // 2^55 a full scale
        }
        std::printf("    the kernel, its g held at the corner %.6f (the word %d), on the worst input of ic%d (its sum of "
                    "magnitudes there %.3f): the state reaches %.3f full scales and is at its limit in %zu of %zu frames\n",
                    middle, word, which + 1, sum, top, at, frames);
    }
}

} // namespace

int main() {
    std::printf("== shelf: 6.6's count on a shelf, against the library's make() and its kernel\n");
    run(r::high_shelf, "high shelf", 24.0f, 91.0f, 0.10, 0.16);
    run(r::low_shelf, "low shelf", 12.0f, 91.0f, 0.26, 0.32);
    run(r::high_shelf, "high shelf", 24.0f, 91.0f, 0.10, 0.149);
    run(r::lowpass, "low-pass", 0.0f, 91.0f, 0.10, 0.16);
    return 0;
}
