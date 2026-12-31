// Copyright 2026 Timothy Place
//
// tail.cpp: double's exact tail for rows whose poles are beside z = 1, built with no guard
// (-DSKETCH_ROWS_GUARD=0) so that each is made. Part 1: 300 random complex pairs a decade, angle and 1 - r
// near 10^-d; the pole's own decay is ln(max / min normal) / -ln r frames; counted are the designs whose
// tail is under 0.99 of it, by the search over A^(2^j) alone (what from_spec(biquad_spec) states) and by
// the larger of the search and the slowest pole's decay (what a rows design states), and how many of them
// the guard's first form would keep. Part 2: the review's low-pass at 2e-8, an impulse run for each tail,
// the largest output in the 65,536 frames that end at it.
#include <chrono>

#include "rows_support.h"

double after(const biquad_design<double>& d, std::size_t frames) {
    const biquad<double, 1>             stage(d);
    static biquad<double, 1>::state     st;
    static biquad<double, 1>::workspace ws;
    st = {};
    stage_traits<biquad<double, 1>>::reset(stage, st);
    std::vector<double> x(1 << 16);
    x[0]        = 1;
    double last = 0;
    for (std::size_t n = 0; n < frames; n += x.size()) {
        stage.run(st, ws, span<const double>(x.data(), x.size()), span<double>(x.data(), x.size()));
        last = 0;
        for (double& v : x) {
            last = std::fmax(last, std::fabs(v));
            v    = 0;
        }
    }
    return last;
}
int main() {
    _mm_setcsr(_mm_getcsr() | 0x8040);
    std::mt19937_64                        g(3);
    std::uniform_real_distribution<double> u(0, 1);
    const double span_nepers = std::log(1.797e308) - std::log(2.2250738585072014e-308), least = std::tan(k_pi * 1e-5) * 0.9990234375;
    for (int dec = 2; dec <= 9; ++dec) {
        int    n = 0, kept = 0, search_short = 0, search_short_kept = 0, both_short = 0, endless = 0;
        double worst_search = 1e300, worst_both = 1e300;
        for (int i = 0; i < 300; ++i) {
            const double th = std::pow(10, -dec - u(g)), e = std::pow(10, -dec - 3 * u(g)), r = 1 - e;
            const row5   x{1, 0, 0, -2 * r * std::cos(th), r * r};
            if (x[3] * x[3] / 4 - x[4] >= 0) continue;
            const auto d = biquad_design<double>::from_spec(biquad_rows<1>{{{x}}, 0, latency_band::everywhere});
            if (!d) continue;
            ++n;
            const bool        guard  = detail::rows_corners(span<const detail::biquad_row<double>>(&x, 1))[0] >= least;
            const double      want   = span_nepers / (-0.5 * std::log(x[4]));
            const std::size_t search = detail::design_exact_tail<double, 1>({{x}});
            kept += guard;
            if (d->tail_frames() == std::numeric_limits<std::size_t>::max()) ++endless;
            if (static_cast<double>(search) < 0.99 * want) {
                ++search_short;
                search_short_kept += guard;
            }
            if (static_cast<double>(d->tail_frames()) < 0.99 * want) ++both_short;
            worst_search = std::fmin(worst_search, static_cast<double>(search) / want);
            worst_both   = std::fmin(worst_both, static_cast<double>(d->tail_frames()) / want);
        }
        std::printf("angle and 1 - r near 1e-%d: %3d pairs made, the guard keeps %3d; under 0.99 of the pole's decay: the search alone %3d (of the kept %d, least ratio %.3g), the larger of the two %d (least ratio %.6g); without end %d\n",
                    dec, n, kept, search_short, search_short_kept, worst_search, both_short, worst_both, endless);
    }
    const double f = 2e-8, w = 2 * k_pi * f, al = std::sin(w) / (2 * .7071), c = std::cos(w), a0 = 1 + al;
    const row5   r{0, 0, al / a0, -2 * c / a0, (1 - al) / a0};
    const auto   d = biquad_design<double>::from_spec(biquad_rows<1>{{{r}}, 0, latency_band::passband});
    if (!d) {
        std::puts(status_words(d.error()));
        return 0;
    }
    const std::size_t search = detail::design_exact_tail<double, 1>({{r}});
    std::printf("low-pass 2e-8, Q 0.7071, numerator al z^-2: the search's tail %zu, the rows design's %zu, practical %zu, residue %.3g\n", search,
                d->tail_frames(), d->practical_tail_frames(), double(d->flush_residue()));
    auto t0 = std::chrono::steady_clock::now();
    std::printf("  an impulse, the largest output in the 65,536 frames ending at the search's tail: %.3g\n", after(*d, search));
    if (d->tail_frames() < 30000000000ull) {
        std::printf("  and in those ending at the rows design's tail: %.3g\n", after(*d, d->tail_frames()));
    }
    std::printf("  (%.0f s)\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
}
