// Copyright 2026 Timothy Place
//
// sums.cpp: the reader's sums of three, with what each addition rounded away or left to right
// (-DSKETCH_RESPONSE_PLAIN_SUMS), on float rows a caller may bring: two first-order sections merged, a real
// pole and a real zero each within 1e-4 to 1e-3 of the rate of DC and the other pair anywhere; and an all-pass
// of two such poles, whose gain is exactly 1. Each row is read in float at seven frequencies against the same
// held row in long double. Prints the worst gain error in dB, how many points pass 3e-4 dB, and the worst
// delay error over 1 + |delay|, where the gain is above -20 dB.
#include <cmath>
#include <cstdio>
#include <random>

#include "catenae/response.h"
using namespace catenae;
using L = long double;

int main() {
    std::mt19937                           g(1);
    std::uniform_real_distribution<double> u(0, 1);
    double                                 worst = 0, worst_delay = 0;
    int                                    over = 0, n = 0;
    char                                   where[200] = "";
    for (int i = 0; i < 20000; ++i) {
        const double p1 = std::exp(-6.2832 * (1.04e-4 * std::pow(10, u(g)))), z1 = std::exp(-6.2832 * (1.04e-4 * std::pow(10, u(g))));
        const double p2 = -0.95 + 1.9 * u(g), z2 = -0.95 + 1.9 * u(g), k = std::pow(10, (u(g) - .5) * 2);
        const detail::biquad_row<float> r = {float(k), float(-k * (z1 + z2)), float(k * z1 * z2), float(-(p1 + p2)), float(p1 * p2)};
        const L b0 = r[0], b1 = r[1], b2 = r[2], a1 = r[3], a2 = r[4];
        if (!(1 + a1 + a2 > 0 && 1 - a1 + a2 > 0 && a2 < 1)) {
            continue;
        }
        const auto d = biquad_design<float, 1>::from_table({r}, {0, 0, 1, 1, 0});
        for (float f : {0.0f, 2e-5f, 1e-4f, 1e-3f, 1e-2f, .1f, .4f}) {
            const L x  = std::tan(3.14159265358979323846264338L * static_cast<L>(f));
            const L n0 = b0 + b1 + b2, n1 = 2 * (b0 - b2), n2 = b0 - b1 + b2, d0 = 1 + a1 + a2, d1 = 2 * (1 - a2), d2 = 1 - a1 + a2;
            const L nr = n0 - n2 * x * x, ni = n1 * x, dr = d0 - d2 * x * x, di = d1 * x;
            const L m  = std::sqrt((nr * nr + ni * ni) / (dr * dr + di * di));
            if (m < 0.1L) {
                continue;
            }
            const L    delay = (d1 * (d0 + d2 * x * x) / (dr * dr + di * di) - n1 * (n0 + n2 * x * x) / (nr * nr + ni * ni)) * (1 + x * x) / 2;
            const auto y     = response_at(d, f);
            const double e   = std::fabs(20 * std::log10(std::hypot(static_cast<double>(y.re), static_cast<double>(y.im)) / static_cast<double>(m)));
            const double ed  = std::fabs(static_cast<double>(group_delay_at(d, f)) - static_cast<double>(delay)) / (1 + std::fabs(static_cast<double>(delay)));
            ++n;
            over += e > 3e-4;
            worst_delay = std::fmax(worst_delay, ed);
            if (e > worst) {
                worst = e;
                std::snprintf(where, sizeof where, "zeros %.6f %.4f poles %.6f %.4f at %g", z1, z2, p1, p2, static_cast<double>(f));
            }
        }
    }
    std::printf("two real poles and zeros, %d points: worst %.3g dB (%s), %d over 3e-4 dB; delay %.3g\n", n, worst, where, over, worst_delay);
    worst = 0;
    for (int i = 0; i < 20000; ++i) {
        const double p1 = std::exp(-6.2832 * (1.04e-4 * std::pow(10, u(g)))), p2 = -.95 + 1.9 * u(g);
        const float  a1 = float(-(p1 + p2)), a2 = float(p1 * p2);
        const auto   d  = biquad_design<float, 1>::from_table({detail::biquad_row<float>{a2, a1, 1.f, a1, a2}}, {0, 0, 1, 1, 0});
        for (float f : {0.f, 2e-5f, 1e-4f, 1e-3f}) {
            const auto y = response_at(d, f);
            worst        = std::fmax(worst, std::fabs(20 * std::log10(std::hypot(static_cast<double>(y.re), static_cast<double>(y.im)))));
        }
    }
    std::printf("an all-pass of two real poles, one near DC, 80000 points: worst %.3g dB from 0\n", worst);
}
