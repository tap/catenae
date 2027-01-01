// Copyright 2026 Timothy Place
//
// decay.cpp: the review's low-pass at 2e-8 in double, an impulse's envelope as it runs: the largest output
// in each stretch of 2^26 frames at twelve places up to the rows design's tail, beside r^n, the pole's own
// decay from 1. With no guard (-DSKETCH_ROWS_GUARD=0). FTZ and DAZ are set, as the battery's host has them;
// an argument of "ieee" leaves them clear.
#include "rows_support.h"

int main(int argc, char**) {
    if (argc < 2) _mm_setcsr(_mm_getcsr() | 0x8040);
    const double f = 2e-8, w = 2 * k_pi * f, al = std::sin(w) / (2 * .7071), c = std::cos(w), a0 = 1 + al;
    const row5   r{0, 0, al / a0, -2 * c / a0, (1 - al) / a0};
    const auto   d = biquad_design<double>::from_spec(biquad_rows<1>{{{r}}, 0, latency_band::passband});
    if (!d) return 1;
    const biquad<double, 1>             stage(*d);
    static biquad<double, 1>::state     st;
    static biquad<double, 1>::workspace ws;
    stage_traits<biquad<double, 1>>::reset(stage, st);
    std::vector<double> x(1 << 16);
    x[0] = 1;
    const double      rate  = -0.5 * std::log(r[4]);
    const std::size_t total = d->tail_frames(), step = total / 12;
    double            most  = 0;
    for (std::size_t n = 0, next = step; n < total; n += x.size()) {
        stage.run(st, ws, span<const double>(x.data(), x.size()), span<double>(x.data(), x.size()));
        for (double& v : x) {
            most = std::fmax(most, std::fabs(v));
            v    = 0;
        }
        if ((n >> 26) != ((n + x.size()) >> 26) && n + (1u << 26) < next) most = 0; // keep the last stretch only
        if (n + x.size() >= next) {
            std::printf("%s at %12zu frames: the envelope %.3e, e^(-n ln(1/r)) = 1e%.1f\n", argc < 2 ? "ftz" : "ieee", n + x.size(), most,
                        -rate * static_cast<double>(n + x.size()) / std::log(10.0));
            std::fflush(stdout);
            most = 0;
            next += step;
        }
    }
}
