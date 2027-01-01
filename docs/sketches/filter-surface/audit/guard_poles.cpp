// Copyright 2026 Timothy Place
//
// guard_poles.cpp: what guard 1p keeps. One row of two real poles, one far under float's lowest frequency (a
// tangent of 1e-8 to 3e-4) and one that puts the pair's geometric-mean corner at 3.2e-4 to 3.2e-2, so above it,
// with a low-pass, a high-pass or a band-pass numerator. Each is made in double and in float from the same
// rows, and the two designs are read in double at DC, Nyquist and 96 points an octave of the tangent, where the
// double design's gain is within 40 dB of its largest: the largest difference in dB of those the guard keeps.
#include "rows_support.h"

int main() {
    std::mt19937                           gen(5);
    std::uniform_real_distribution<double> u(0, 1);
    const auto between = [&](double lo, double hi) { return std::exp(std::log(lo) + u(gen) * (std::log(hi) - std::log(lo))); };
    int        made = 0, kept = 0, refused = 0, past[3] = {0, 0, 0};
    double     worst = 0;
    char       at[240] = "";
    for (int i = 0; i < 20000; ++i) {
        const double p1 = between(1e-8, 3e-4), corner = between(3.2e-4, 3.2e-2), p2 = corner * corner / p1;
        const int    kind = i % 3;
        const double d0 = (1 + p1) * (1 + p2), d1 = (1 + p1) * (p2 - 1) + (p1 - 1) * (1 + p2), d2 = (p1 - 1) * (p2 - 1);
        const row5   r = kind == 0   ? row5{p1 * p2 / d0, 2 * p1 * p2 / d0, p1 * p2 / d0, d1 / d0, d2 / d0}
                         : kind == 1 ? row5{1 / d0, -2 / d0, 1 / d0, d1 / d0, d2 / d0}
                                     : row5{p2 / d0, 0, -p2 / d0, d1 / d0, d2 / d0};
        const biquad_rows<1> rows{{{r}}, kind == 1 ? 0.5 : 0.0, latency_band::everywhere};
        const auto           wide = biquad_design<double, 1>::from_spec(rows);
        if (!wide) continue;
        ++made;
        const auto narrow = biquad_design<float, 1>::from_spec(rows);
        if (!narrow) {
            ++refused;
            continue;
        }
        ++kept;
        std::vector<double> gw, gn, fs;
        double              most = 0;
        const auto          add  = [&](double f) {
            const auto a = response_at(*wide, f), b = response_at(*narrow, f);
            gw.push_back(std::hypot(a.re, a.im)), gn.push_back(std::hypot(b.re, b.im)), fs.push_back(f);
            most = std::fmax(most, gw.back());
        };
        add(0.0), add(0.5);
        for (int j = -30 * 96; j <= 12 * 96; ++j) add(std::atan(std::exp2(j / 96.0)) / k_pi);
        double here = 0, where = 0;
        for (std::size_t j = 0; j < gw.size(); ++j)
            if (gw[j] >= 0.01 * most) {
                const double db = gn[j] > 0 ? std::fabs(20 * std::log10(gn[j] / gw[j])) : 400.0;
                if (db > here) here = db, where = fs[j];
            }
        past[0] += here > 0.5, past[1] += here > 1.593, past[2] += here > 3;
        if (here > worst) {
            worst = here;
            std::snprintf(at, sizeof at, "kind %d, poles at tangents %.3g and %.3g (corner %.3g): %.2f dB at f %.3g; nominal float %g, double %g; exact tail float %zu, double %zu",
                          kind, p1, p2, corner, here, where, static_cast<double>(narrow->latency().nominal), static_cast<double>(wide->latency().nominal),
                          narrow->tail_frames(), wide->tail_frames());
        }
    }
    std::printf("%d rows made in double; in float %d kept and %d refused\n", made, kept, refused);
    std::printf("of those kept, the float design is from the double one by over 0.5 dB in %d, over 1.593 dB in %d, over 3 dB in %d\n", past[0], past[1], past[2]);
    std::printf("the largest: %s\n", at);
}
