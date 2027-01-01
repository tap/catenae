// Copyright 2026 Timothy Place
//
// fir.cpp: the FIR's entry, a spec of taps taken by from_spec(). For each set of taps: the stated form,
// the measured form in each band with the reader's delay at the reference beside it, the deviation the
// same points give at other floors (computed here from the reader's response_at and group_delay_at over
// the points i / 2048), the dense delay's range in long double, and the linear-phase form. Then the
// statuses.
#include <limits>
#include <vector>

#include "catenae/fir.h"
#include "rows_support.h"

template <typename E>
const char* word(const E& e) {
    return e ? "made" : e.error() == status::invalid_argument ? "invalid_argument" : e.error() == status::out_of_range ? "out_of_range" : "another";
}
// The delay of taps in long double, and where their sum is nothing the limit by the next moments.
template <std::size_t N>
long double delay_of(const std::array<double, N>& h, long double f) {
    const long double w = 2 * 3.14159265358979323846264338327950288L * f;
    for (int m = 0; m < 4; ++m) {
        long double lr = 0, li = 0, hr = 0, hi = 0, terms = 0;
        for (std::size_t n = 0; n < N; ++n) {
            const long double v = static_cast<long double>(h[n]) * std::pow(static_cast<long double>(n), m), c = std::cos(w * n), s = -std::sin(w * n);
            lr += v * c; li += v * s; hr += v * n * c; hi += v * n * s; terms += std::fabs(v);
        }
        const long double mag = lr * lr + li * li;
        if (mag > 1e-30L * terms * terms || m == 3) return mag > 0 ? (hr * lr + hi * li) / (mag * (m + 1)) : 0;
    }
    return 0;
}
template <typename S, std::size_t N>
void measure(const char* fmt, const char* name, const std::array<double, N>& h, double ref) {
    using any = fir_design<S, N, fir_phase::any>;
    if constexpr (!any::holds_by_value) {
        std::printf("%s, %s, %zu taps: longer than a design held by value, which is all the sketch's entry makes\n", name, fmt, N);
        return;
    }
    else {
    std::printf("%s, %s, %zu taps, read at %g\n", name, fmt, N, ref);
    for (int b = 0; b < 2; ++b) {
        const auto band = b ? latency_band::passband : latency_band::everywhere;
        const auto d    = any::from_spec(fir_taps<N>{h, ref, band});
        if (!d) {
            std::printf("  measured, %-10s %s\n", b ? "passband" : "everywhere", word(d));
            continue;
        }
        const double at = group_delay_at(*d, ref);
        std::printf("  measured, %-10s {%.9g, %.6g}; the reader at the reference %.9g (%s)\n", b ? "passband" : "everywhere",
                    double(d->latency().nominal), double(d->latency().deviation), at, same_bits(static_cast<float>(at), d->latency().nominal) ? "same bits" : "DIFFERS");
        if (b) continue;
        double largest = 0;
        for (int i = 0; i <= 1024; ++i) {
            const auto r = response_at(*d, i / 2048.0);
            largest      = std::fmax(largest, r.re * r.re + r.im * r.im);
        }
        std::printf("  the deviation by the fraction of the peak's gain a point must reach:");
        for (double floor : {0.0, 1e-12, 1e-8, 1e-6, 1e-4, 0.4921875}) {
            double worst = 0;
            for (int i = 0; i <= 1024; ++i) {
                const auto r = response_at(*d, i / 2048.0);
                if (r.re * r.re + r.im * r.im >= floor * largest) worst = std::fmax(worst, std::fabs(group_delay_at(*d, i / 2048.0) - at));
            }
            std::printf(" %s %.6g%s", floor == 0.0 ? "any" : floor == 1e-12 ? "1e-6" : floor == 1e-8 ? "1e-4" : floor == 1e-6 ? "1e-3" : floor == 1e-4 ? "1e-2" : "-3 dB", worst, floor < 0.4 ? "," : "\n");
        }
    }
    long double lo = 1e300L, hi = -1e300L;
    for (int i = 0; i <= 20000; ++i) {
        const long double v = delay_of(h, i / 40000.0L);
        lo = std::fmin(lo, v); hi = std::fmax(hi, v);
    }
    std::printf("  the given taps' delay over 20,001 points, in long double: %.6Lg to %.6Lg\n", lo, hi);
    const auto said = any::from_spec(fir_taps<N>{h}, stage_latency{static_cast<float>(N - 1) * 0.5f, 0.25f});
    std::printf("  stated {%g, 0.25}: %s", (N - 1) * 0.5, word(said));
    if (said) std::printf(", reports {%g, %g}", double(said->latency().nominal), double(said->latency().deviation));
    const auto lin = fir_design<S, N>::from_spec(fir_taps<N>{h});
    std::printf("; linear phase: %s", word(lin));
    if (lin) std::printf(", reports {%g, %g}, the reader %g", double(lin->latency().nominal), double(lin->latency().deviation), group_delay_at(*lin, 0.1));
    std::printf("\n");
    }
}
int main() {
    std::array<double, 64> mean{};
    for (double& v : mean) v = 1.0 / 64;
    std::array<double, 9> comb{};
    comb[0] = comb[8] = 0.5;
    std::array<double, 31> low{};   // a Hamming-windowed low-pass at 0.1: stopband zeros beside the grid
    for (int n = 0; n < 31; ++n) {
        const double x = n - 15, s = x == 0 ? 0.2 : std::sin(2 * k_pi * 0.1 * x) / (k_pi * x);
        low[n]         = s * (0.54 - 0.46 * std::cos(2 * k_pi * n / 30));
    }
    std::array<double, 31> minimum = low;   // the same taps made lopsided: no linear phase
    for (int n = 0; n < 31; ++n) minimum[n] *= std::pow(0.9, n);
    const std::array<double, 2> inside{{0.5, -0.4995}}, outside{{-0.4995, 0.5}}, early{{0.25, 0.5}};
    std::array<double, 3> grid{{0.5, 0.0, 0.5}};   // a zero pair at 1/4, a grid point
    for (int f = 0; f < 3; ++f) {
        const char* fmt = f == 0 ? "f64" : f == 1 ? "f32" : "q15";
#define EACH(name, taps, ref)                                 \
    if (f == 0) measure<double>(fmt, name, taps, ref);        \
    else if (f == 1) measure<float>(fmt, name, taps, ref);    \
    else measure<q15>(fmt, name, taps, ref)
        EACH("the mean of 64", mean, 0.0);
        EACH("the mean of 64, read at its zero 1/64", mean, 1.0 / 64);
        EACH("the comb (1 + z^-8) / 2", comb, 0.0);
        EACH("the comb, read at its zero 1/16", comb, 1.0 / 16);
        EACH("(1 + z^-2) / 2, read at its zero 1/4", grid, 0.25);
        EACH("a windowed low-pass at 0.1", low, 0.0);
        EACH("the low-pass times 0.9^n", minimum, 0.0);
        EACH("(1 - 0.999 z^-1) / 2, read at 1/2", inside, 0.5);
        EACH("(1 - 0.999 z^-1) / 2, read at 0", inside, 0.0);
        EACH("(-0.999 + z^-1) / 2, read at 0", outside, 0.0);
        EACH("0.25 + 0.5 z^-1, read at 0", early, 0.0);
    }
    const double nan = std::nan("");
    using any5       = fir_design<float, 5, fir_phase::any>;
    using q5         = fir_design<q15, 5, fir_phase::any>;
    const std::array<double, 5> ok{{0.1, 0.2, 0.4, 0.2, 0.1}}, lop{{0.1, 0.2, 0.4, 0.2, 0.11}}, bad{{0.1, nan, 0.4, 0.2, 0.1}}, big{{0.1, 0.2, 1.5, 0.2, 0.1}},
        huge{{1e39, 0, 0, 0, 0}}, none{}, anti{{0.1, 0.2, 0.0, -0.2, -0.1}}, nearly{{0.1, 0.2, 0.4, 0.2, 0.1000001}};
    std::printf("statuses\n");
    std::printf("  a NaN tap: measured %s, stated %s, linear %s\n", word(any5::from_spec(fir_taps<5>{bad})), word(any5::from_spec(fir_taps<5>{bad}, {2, 0})), word(fir_design<float, 5>::from_spec(fir_taps<5>{bad})));
    std::printf("  a tap of 1.5: float %s, q15 %s (its coefficient is Q1.14)\n", word(any5::from_spec(fir_taps<5>{big})), word(q5::from_spec(fir_taps<5>{big})));
    std::printf("  a tap of 1e39: float %s, double %s\n", word(any5::from_spec(fir_taps<5>{huge})), word((fir_design<double, 5, fir_phase::any>::from_spec(fir_taps<5>{huge}))));
    std::printf("  taps all 0: measured %s, stated %s\n", word(any5::from_spec(fir_taps<5>{none})), word(any5::from_spec(fir_taps<5>{none}, {2, 0})));
    std::printf("  a NaN reference %s, a reference of 0.6 %s, a band that names none %s\n", word(any5::from_spec(fir_taps<5>{ok, nan})), word(any5::from_spec(fir_taps<5>{ok, 0.6})),
                word(any5::from_spec(fir_taps<5>{ok, 0.0, static_cast<latency_band>(7)})));
    std::printf("  stated: a NaN nominal %s, an infinite deviation %s, a deviation of -1 %s, a nominal of -2 %s\n", word(any5::from_spec(fir_taps<5>{ok}, {std::nanf(""), 0})),
                word(any5::from_spec(fir_taps<5>{ok}, {2, std::numeric_limits<float>::infinity()})), word(any5::from_spec(fir_taps<5>{ok}, {2, -1})), word(any5::from_spec(fir_taps<5>{ok}, {-2, 0})));
    std::printf("  linear phase: symmetric %s, antisymmetric %s, the last tap 0.11 %s, the last tap 0.1000001 in float %s, in q15 %s (rounded, it is symmetric)\n",
                word(fir_design<float, 5>::from_spec(fir_taps<5>{ok})), word(fir_design<float, 5>::from_spec(fir_taps<5>{anti})), word(fir_design<float, 5>::from_spec(fir_taps<5>{lop})),
                word(fir_design<float, 5>::from_spec(fir_taps<5>{nearly})), word(fir_design<q15, 5>::from_spec(fir_taps<5>{nearly})));
    // a stage made from the taps design runs
    const auto d = any5::from_spec(fir_taps<5>{lop});
    if (d) {
        const fir<float, 1, 5, fir_phase::any> stage(*d);
        std::printf("  a stage of the measured design reports a latency of {%g, %g}\n", double(stage.latency().nominal), double(stage.latency().deviation));
    }
}
