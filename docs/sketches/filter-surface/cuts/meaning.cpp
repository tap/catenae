// Copyright 2026 Timothy Place
// What a spec's order means, and what each format refuses.
//   1  svf, an order given: each section's 1/Q (the row's k) at q of 0.5 and of 4 (q is not read) and at
//      resonance 0, 0.5 and 0.9 (the sharpest pair's 1/Q times 1 - resonance; an order of 1 has no pair), with the
//      response's level at the corner and its peak, from the design's own rows in double.
//   2  the corners each format makes, both families, both responses, orders 1 to 8 asked in the spec of the
//      largest type (butterworth_design<S, 8>, svf_design<S, 4>): the lowest and the highest corner made, found on
//      200 corners spaced by ratio from 1e-7 to 0.4999999 and then by bisection, and the status either side.
//   3  the same statuses for what the spec itself refuses: an order above the type's, an order with a response
//      that is no cut, a response that is no enumerator.
//
//   ./build.sh TREE OUT/meaning meaning.cpp && OUT/meaning > meaning.txt
#include <complex>
#include "cuts_support.h"
using namespace cuts;

/// What a made design answers here: no status of the library's is 0.
constexpr status made_ok = static_cast<status>(0);

/// |H| of an svf design's rows at f cycles per sample: a section's low node is 1 / (s^2 + k s + 1) and its band
/// node s times that, s = j tan(pi f) / g.
template <std::size_t K>
double level(const svf_design<double, K>& d, double f) {
    std::complex<double> h = 1;
    for (const auto& r : d.rows()) {
        const std::complex<double> s(0.0, std::tan(pi * f) / r[0]);
        const std::complex<double> low = 1.0 / (s * s + r[1] * s + 1.0);
        h *= r[2] + r[3] * s * low + r[4] * low;
    }
    return std::abs(h);
}

static void orders() {
    const double fc = 1000.0 / 48000;
    std::puts("1  svf_design<double, 4>, a low-pass at 1 kHz of 48 kHz, an order in the spec: each section's 1/Q, the level "
              "at the corner and the peak");
    for (unsigned n = 1; n <= 8; ++n) {
        for (const auto& qr : {std::pair<double, double>{0.5, 0.0}, {4.0, 0.0}, {4.0, 0.5}, {4.0, 0.9}}) {
            const auto d = svf_design<double, 4>::from_spec(
                svf_spec<double>{}.with_frequency(fc).with_order(n).with_q(qr.first).with_resonance(qr.second));
            if (!d) {
                std::printf("   order %u q %.1f resonance %.1f: %s\n", n, qr.first, qr.second, status_words(d.error()));
                continue;
            }
            std::printf("   order %u q %.1f resonance %.1f: 1/Q", n, qr.first, qr.second);
            for (const auto& r : d->rows()) {
                const bool idle = r[2] == 1.0 && r[3] == 0.0 && r[4] == 0.0;
                const bool first = r[1] == 2.0 && !idle && (r[3] == 1.0 || r[3] == -1.0) && r[4] == r[3];
                if (idle) {
                    std::printf("   (idle)");
                }
                else if (first) {
                    std::printf("  (first)");
                }
                else {
                    std::printf(" %8.5f", r[1]);
                }
            }
            double peak = 0;
            for (int i = 1; i < 4000; ++i) {
                peak = std::max(peak, level(*d, 0.5 * i / 4000.0));
            }
            std::printf("; at the corner %7.3f dB, peak %6.3f dB\n", db(level(*d, fc)), db(peak));
        }
    }
    std::puts("   the type's own order (order 0) for comparison, where q and resonance are read as today:");
    for (const auto& qr : {std::pair<double, double>{0.5, 0.0}, {4.0, 0.0}, {4.0, 0.9}}) {
        const auto one = svf_design<double, 1>::from_spec(svf_spec<double>{}.with_frequency(fc).with_q(qr.first).with_resonance(qr.second));
        const auto four = svf_design<double, 4>::from_spec(svf_spec<double>{}.with_frequency(fc).with_q(qr.first).with_resonance(qr.second));
        std::printf("   q %.1f resonance %.1f: one section 1/Q %.5f, at the corner %.3f dB; four sections 1/Q %.5f %.5f %.5f %.5f, "
                    "at the corner %.3f dB\n",
                    qr.first, qr.second, one->rows()[0][1], db(level(*one, fc)), four->rows()[0][1], four->rows()[1][1],
                    four->rows()[2][1], four->rows()[3][1], db(level(*four, fc)));
    }
}

template <typename Make>
void range(const char* label, Make&& make) {
    // make(f) returns the status: ok where made.
    double lowest = 0, highest = 0;
    int made = 0, gaps = 0;
    bool was = false, any = false;
    const int points = 200;
    for (int i = 0; i < points; ++i) {
        const double f = 1e-7 * std::pow(0.4999999 / 1e-7, double(i) / (points - 1));
        const bool ok = make(f) == made_ok;
        if (ok) {
            ++made;
            if (!any) {
                lowest = f;
            }
            highest = f;
            gaps += any && !was;
            any = true;
        }
        was = ok;
    }
    if (!any) {
        std::printf("%s: none made (%s)\n", label, status_words(make(0.01)));
        return;
    }
    // Bisection between the last refused and the first made, at each end.
    double lo_bad = lowest / std::pow(0.4999999 / 1e-7, 1.0 / (points - 1)), lo_good = lowest;
    if (make(1e-7) == made_ok) {
        lo_bad = lo_good = 1e-7;
    }
    for (int i = 0; i < 40 && lo_bad < lo_good; ++i) {
        const double mid = std::sqrt(lo_bad * lo_good);
        (make(mid) == made_ok ? lo_good : lo_bad) = mid;
    }
    double hi_good = highest, hi_bad = std::min(0.5, highest * std::pow(0.4999999 / 1e-7, 1.0 / (points - 1)));
    if (make(0.4999999) == made_ok) {
        hi_bad = hi_good = 0.4999999;
    }
    for (int i = 0; i < 40 && hi_good < hi_bad; ++i) {
        const double mid = 0.5 * (hi_good + hi_bad);
        (make(mid) == made_ok ? hi_good : hi_bad) = mid;
    }
    std::printf("%s: from %.6g (%.4g Hz of 48 kHz; below it: %s) to %.7g (%.6g Hz; above it: %s)%s\n", label, lo_good,
                lo_good * 48000, lo_good > 1e-7 ? status_words(make(lo_bad)) : "made to 1e-7", hi_good, hi_good * 48000,
                hi_good < 0.4999999 ? status_words(make(hi_bad)) : "made to 0.4999999",
                gaps ? "; NOT one range: refused between" : "");
}

template <typename S>
void corners(const char* name) {
    std::printf("\n%s: the format's stated limits: biquad min_frequency %.6g, so to %.7g; svf %.6g to %.7g\n", name,
                double(min_frequency<S>), 0.5 - double(min_frequency<S>), double(svf_min_frequency<S>),
                double(svf_max_frequency<S>));
    for (int hp = 0; hp < 2; ++hp) {
        for (unsigned n = 1; n <= 8; ++n) {
            char label[96];
            std::snprintf(label, sizeof label, "   %-6s biquad %-9s order %u", name, hp ? "high-pass" : "low-pass", n);
            range(label, [&](double f) {
                const auto d = butterworth_design<S, 8>::from_spec(bq(f, hp, n));
                return d ? made_ok : d.error();
            });
        }
        for (unsigned n = 1; n <= 8; ++n) {
            char label[96];
            std::snprintf(label, sizeof label, "   %-6s svf    %-9s order %u", name, hp ? "high-pass" : "low-pass", n);
            range(label, [&](double f) {
                const auto d = svf_design<S, 4>::from_spec(sv<S>(f, hp, n));
                return d ? made_ok : d.error();
            });
        }
    }
}

static void refusals() {
    std::puts("\n3  what the spec itself refuses, in float (the same statuses in every format)");
    const auto say = [](const char* what, status s) { std::printf("   %-78s %s\n", what, s == made_ok ? "made" : status_words(s)); };
    const auto of = [](const auto& d) { return d ? made_ok : d.error(); };
    say("butterworth_design<float, 4>, order 5", of(butterworth_design<float, 4>::from_spec(bq(0.02, 0, 5))));
    say("butterworth_design<float, 4>, order 4", of(butterworth_design<float, 4>::from_spec(bq(0.02, 0, 4))));
    say("butterworth_design<float, 3>, order 3 (two sections, one first-order)", of(butterworth_design<float, 3>::from_spec(bq(0.02, 0, 3))));
    say("butterworth_design<float, 4>, a response that is no enumerator",
        of(butterworth_design<float, 4>::from_spec(butterworth_spec{}.with_response(butterworth_response(2)))));
    say("svf_design<float, 2>, order 5", of(svf_design<float, 2>::from_spec(sv<float>(0.02, 0, 5))));
    say("svf_design<float, 3>, order 5 (three sections)", of(svf_design<float, 3>::from_spec(sv<float>(0.02, 0, 5))));
    say("svf_design<float, 3>, order 0: the type's own, 6", of(svf_design<float, 3>::from_spec(sv<float>(0.02, 0, 0))));
    say("svf_design<float, 4>, order 3 with a band-pass",
        of(svf_design<float, 4>::from_spec(svf_spec<float>{}.with_response(svf_response::bandpass).with_order(3))));
    say("svf_design<float, 4>, order 3 with a bell",
        of(svf_design<float, 4>::from_spec(svf_spec<float>{}.with_response(svf_response::bell).with_order(3))));
    say("svf_controlled_design<float, 4>, order 3, a low-pass over 0.005 to 0.2",
        of(svf_controlled_design<float, 4>::from_spec(sv<float>(0.02, 0, 3), svf_control_range<float>{0.005f, 0.2f})));
}

int main() {
    flush_to_zero();
    orders();
    std::puts("\n2  the corners each format makes (cycles per sample)");
    corners<float>("float");
    corners<double>("double");
    corners<q31>("q31");
    corners<q4_27>("q4_27");
    corners<q15>("q15");
    refusals();
}
